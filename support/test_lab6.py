#!/usr/bin/env python3
"""Disk boot, filesystem invariants, and six actual QEMU warm resets."""
import argparse
import json
from pathlib import Path
import shutil
import tempfile

from check_fs import Image
from test_lab3 import Qemu, ROOT


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--kernel-only', action='store_true')
    parser.add_argument('--log-dir', type=Path)
    args = parser.parse_args()
    logs = args.log_dir or Path(tempfile.mkdtemp(prefix='oslab6-tests-'))
    logs.mkdir(parents=True, exist_ok=True)
    print(f'Logs: {logs}', flush=True)
    baseline = Image(ROOT / 'fs.img')
    baseline.audit()
    disk = logs / 'functional.img'
    shutil.copy2(ROOT / 'fs.img', disk)
    q = Qemu(logs, 'functional', disk=disk)
    try:
        q.boot()
        assert b'FS exec /sh from disk PASS' in q.data
        if args.kernel_only:
            assert b'BIOTEST hit=1-read FIFO victim=1936 dirty-writeback PASS slots=13' in q.data
            assert b'LOGTEST five-writes one-pin one-block persisted PASS cap=10' in q.data
            print('PASS buffer hit, FIFO, dirty eviction and WAL absorption', flush=True)
        initial = q.free_count()
        q.command('fstest', 'FSTEST all PASS', 120)
        q.command('fstest', 'FSTEST all PASS', 120)
        assert q.free_count() == initial
    finally:
        q.close()
    image = Image(disk)
    info = image.audit()
    assert image.allocated == baseline.allocated and set(image.inodes) == set(baseline.inodes)
    print(f'PASS exact disk block/inode conservation after repeated fstest: {info}', flush=True)
    if args.kernel_only:
        print('LAB6 kernel all PASS', flush=True)
        return

    q = Qemu(logs, 'stress', disk=disk)
    try:
        q.boot()
        q.command('fsstress', 'T1 PASS: concurrent rw .* consistent', 60)
        q.command('echo hi', r'T5-3 PASS: argc=2 argv\[0\]=echo aligned')
    finally:
        q.close()
    print(f'PASS fsstress on-disk ownership: {Image(disk).audit()}', flush=True)

    records = []
    for stage in range(6):
        disk = logs / f'crash-{stage}.img'
        shutil.copy2(ROOT / 'fs.img', disk)
        q = Qemu(logs, f'crash-{stage}', disk=disk)
        expected = 'OLD-CONTENT' if stage < 3 else f'STAGE-{stage}-COMMITTED'
        try:
            q.boot()
            q.send(f'crashtest {stage}\n')
            q.expect(rf'\[crash\] injecting power-off at stage {stage}', 60)
            recovery = q.expect(r'LOG recovery n=(\d+) replay=(\d+)')
            n, replay = (int(recovery.group(i)) for i in (1, 2))
            assert (n, replay) == ((0, 0) if stage < 3 else (2, 1))
            q.expect('sh> ')
            q.command('cat crashfile', expected)
        finally:
            q.close()
        image = Image(disk)
        image.audit()
        ino = image.directory(1)['crashfile']
        payload = image.contents(ino)
        assert payload == (expected + '\n').encode()
        before = disk.read_bytes()
        q = Qemu(logs, f'reboot-{stage}', disk=disk)
        try:
            q.boot()
            assert b'LOG recovery n=0 replay=0' in q.data
            q.command('cat crashfile', expected)
        finally:
            q.close()
        assert disk.read_bytes() == before, 'second boot changed committed disk'
        records.append(dict(stage=stage, boot_log_n=n, replay=replay,
                            content=expected, cleared_header=True, second_boot_unchanged=True))
        print(f'PASS crash stage={stage} n={n} replay={replay}: {expected}', flush=True)
    (logs / 'crash-results.json').write_text(json.dumps(records, indent=2) + '\n')
    print('LAB6 all PASS', flush=True)


if __name__ == '__main__':
    main()
