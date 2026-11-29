#!/usr/bin/env python3
"""Read the course disk format and audit inode, directory and bitmap ownership."""
import argparse
from collections import Counter
from pathlib import Path
import struct

BSIZE = 1024


class Image:
    def __init__(self, path):
        self.data = Path(path).read_bytes()
        fields = struct.unpack_from('<8I', self.data, BSIZE)
        (magic, self.size, nblocks, self.ninodes, self.nlog,
         self.logstart, self.inodestart, self.bmapstart) = fields
        assert magic == 0x10203040 and len(self.data) == self.size * BSIZE
        assert self.size == 2000 and self.nlog == 38
        self.meta = self.bmapstart + (self.size + BSIZE * 8 - 1) // (BSIZE * 8)
        assert nblocks == self.size - self.meta
        self.log_n = struct.unpack_from('<i', self.data, self.logstart * BSIZE)[0]
        self.inodes = {}
        self.owners = {}
        for ino in range(1, self.ninodes):
            off = self.inodestart * BSIZE + ino * 64
            kind, major, minor, links, size, *addrs = struct.unpack_from('<4h14I', self.data, off)
            if kind:
                assert kind in (1, 2, 3) and 0 <= size <= 268 * BSIZE
                self.inodes[ino] = dict(kind=kind, links=links, size=size, addrs=addrs)
        self.allocated = {b for b in range(self.size)
                          if self.data[self.bmapstart * BSIZE + b // 8] & (1 << (b % 8))}

    def block(self, number):
        assert self.meta <= number < self.size
        return self.data[number * BSIZE:(number + 1) * BSIZE]

    def blocks(self, ino):
        inode = self.inodes[ino]
        addrs = inode['addrs']
        return addrs[:12] + (list(struct.unpack('<256I', self.block(addrs[12])))
                            if addrs[12] else [0] * 256)

    def contents(self, ino):
        size = self.inodes[ino]['size']
        blocks = self.blocks(ino)[:(size + BSIZE - 1) // BSIZE]
        assert all(blocks), f'inode {ino} contains a hole'
        return b''.join(self.block(b) for b in blocks)[:size]

    def directory(self, ino):
        assert self.inodes[ino]['kind'] == 1
        entries = {}
        payload = self.contents(ino)
        assert len(payload) % 16 == 0
        for off in range(0, len(payload), 16):
            target, name = struct.unpack_from('<H14s', payload, off)
            if target:
                name = name.split(b'\0', 1)[0].decode('ascii')
                assert name not in entries and target in self.inodes
                entries[name] = target
        assert entries.get('.') == ino and '..' in entries
        return entries

    def audit(self):
        assert self.log_n == 0, f'pending committed transaction: {self.log_n}'
        refs = Counter()
        for ino, inode in self.inodes.items():
            blocks = self.blocks(ino)
            for b in [*blocks, inode['addrs'][12]]:
                if b:
                    assert self.meta <= b < self.size and b not in self.owners, f'duplicate/bad block {b}'
                    self.owners[b] = ino
            if inode['kind'] == 1:
                for name, target in self.directory(ino).items():
                    if name != '.':
                        refs[target] += 1
            elif inode['kind'] == 2:
                self.contents(ino)
        for ino, inode in self.inodes.items():
            assert inode['links'] == refs[ino] and refs[ino] > 0, f'inode {ino}: link mismatch/orphan'
        reachable = set()

        def visit(ino):
            if ino in reachable:
                return
            reachable.add(ino)
            if self.inodes[ino]['kind'] == 1:
                for name, target in self.directory(ino).items():
                    if name not in ('.', '..'):
                        visit(target)

        visit(1)
        assert reachable == set(self.inodes), 'unreachable inode'
        assert self.allocated == set(range(self.meta)) | set(self.owners), 'bitmap ownership mismatch'
        return {'inodes': len(self.inodes), 'allocated_blocks': len(self.allocated), 'log_n': self.log_n}


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('image', type=Path)
    print(Image(parser.parse_args().image).audit())
