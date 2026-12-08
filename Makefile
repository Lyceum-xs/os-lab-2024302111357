CC = riscv64-unknown-elf-gcc
LD = riscv64-unknown-elf-ld
OBJCOPY = riscv64-unknown-elf-objcopy
NM = riscv64-unknown-elf-nm
PYTHON = python3
QEMU = qemu-system-riscv64
CPUS ?= 1
CFLAGS = -Wall -Werror -O -std=gnu99 -mcmodel=medany -ffreestanding \
         -nostdlib -fno-common -ggdb -march=rv64gc -fno-stack-protector \
         -fno-pie -msmall-data-limit=0 -MMD -MP
CFLAGS += $(EXTRA_CFLAGS)
UFLAGS = $(CFLAGS) -I. -Iuser -DSID=2024302111357UL
OBJS = kernel/entry.o kernel/start.o kernel/main.o kernel/string.o \
       kernel/console.o kernel/printf.o kernel/uart.o kernel/plic.o \
       kernel/trap.o kernel/proc.o kernel/syscall.o kernel/sysproc.o \
       kernel/exec.o kernel/trampoline.o kernel/swtch.o \
       kernel/kernelvec.o kernel/kalloc.o kernel/vm.o kernel/vmtest.o kernel/spinlock.o kernel/cowtest.o
OBJS += kernel/bio.o kernel/log.o kernel/sleeplock.o kernel/virtio_disk.o \
        kernel/crash.o kernel/fs.o kernel/file.o kernel/sysfile.o
UPROGS = sh hi spin badecall bufstorm badaccess memcap vmguard vmcopy vmstress vmconcurrent
UPROGS += bench lottery_test stride_test
UPROGS += alt stride_cases schededge
UPROGS += ioedge
UPROGS += zerocopy cowpair echo
UPROGS += cowtest
UPROGS += fsstress cat crashtest
UPROGS += fstest
ULIB = user-flat/ulib.o user-flat/printf.o user-flat/usys.o user-flat/common.o user-flat/sh_input.o

.DEFAULT_GOAL := all
all: kernel/kernel fs.img
.PHONY: clean qemu test test-kernel test-uart test-lab4 test-policy test-sleep test-sched-kernel dump
.SECONDARY:

.PHONY: test-lab1 test-lab2
test-lab1:
	$(PYTHON) support/test_lab1.py

test-lab2: kernel/kernel
	$(PYTHON) support/test_lab2.py

.PHONY: test-lab5 test-cow-kernel
test-lab5: kernel/kernel
	$(PYTHON) support/test_lab5.py

test-cow-kernel:
	$(MAKE) clean
	$(MAKE) EXTRA_CFLAGS=-DLAB5_SELFTEST all
	$(PYTHON) support/test_lab5.py --kernel-only
	$(MAKE) clean
	$(MAKE) all

kernel/kernel: $(OBJS) kernel/kernel-sv39.ld
	$(LD) -T kernel/kernel-sv39.ld -o $@ $(OBJS)

kernel/kernel-sv39.ld: kernel/kernel.ld support/build_images.py
	$(PYTHON) support/build_images.py linker kernel $< $@

kernel/%.o: kernel/%.c
	$(CC) $(CFLAGS) -Ikernel -c -o $@ $<

kernel/crash.o: CFLAGS += -include kernel/crash_compat.h

kernel/%.o: kernel/%.S
	$(CC) $(CFLAGS) -Ikernel -c -o $@ $<

qemu: kernel/kernel fs.img
	$(QEMU) -machine virt -bios none -kernel kernel/kernel -m 128M -smp $(CPUS) -nographic $(QEMUOPTS_FS)

user/usys.S: user/usys.pl kernel/syscall.h
	perl user/usys.pl > $@

user-flat:
	mkdir -p $@

user-flat/user-sv39.ld: user/user.ld support/build_images.py | user-flat
	$(PYTHON) support/build_images.py linker user $< $@

vpath %.c user tests support/tests
user-flat/sh.o: UFLAGS += -Dgets=sh_gets
user-flat/cowpair.o: UFLAGS += -Wno-unused-variable
user-flat/%.o: %.c | user-flat
	$(CC) $(UFLAGS) -c -o $@ $<

user-flat/usys.o: user/usys.S | user-flat
	$(CC) $(UFLAGS) -c -o $@ $<

user-flat/%.elf: user-flat/%.o $(ULIB) user-flat/user-sv39.ld
	$(LD) -T user-flat/user-sv39.ld -o $@ $< $(ULIB)

user-flat/%.bin: user-flat/%.elf
	$(OBJCOPY) -O binary $< $@

test: kernel/kernel fs.img
	$(PYTHON) support/test_lab3.py

HOSTCC ?= cc
QEMUOPTS_FS = -global virtio-mmio.force-legacy=false \
              -drive file=fs.img,if=none,format=raw,id=x0 \
              -device virtio-blk-device,drive=x0,bus=virtio-mmio-bus.0

user/_%: user-flat/%.elf
	$(OBJCOPY) -S $< $@

mkfs/mkfs: mkfs/mkfs.c kernel/fs.h kernel/param.h kernel/types.h kernel/stat.h kernel/course_sid.h
	$(HOSTCC) -Wall -Werror -I. -o $@ $<

fs.img: mkfs/mkfs $(addprefix user/_,$(UPROGS))
	./mkfs/mkfs $@ $(addprefix user/_,$(UPROGS))

test-uart: kernel/kernel fs.img
	$(PYTHON) support/inject_uart.py --tree . --script support/storm.txt --log inject_uart.log

test-lab4: kernel/kernel fs.img
	$(PYTHON) support/test_lab4.py

test-policy: kernel/kernel fs.img
	$(PYTHON) support/test_lab4.py --policy-only

test-sleep: kernel/kernel fs.img
	$(PYTHON) support/test_lab4.py --sleep-only

test-sched-kernel:
	$(MAKE) clean
	$(MAKE) EXTRA_CFLAGS=-DLAB4_SELFTEST all
	$(PYTHON) support/test_lab4.py --kernel-only
	$(MAKE) clean
	$(MAKE) all

test-kernel:
	$(MAKE) clean
	$(MAKE) EXTRA_CFLAGS=-DLAB3_SELFTEST all
	$(PYTHON) support/test_lab3.py --kernel-only
	$(MAKE) clean
	$(MAKE) all

dump: kernel/kernel fs.img
	$(PYTHON) support/test_lab3.py --dump-only

clean:
	rm -f kernel/*.o kernel/*.d kernel/kernel kernel/kernel-sv39.ld kernel/userimg.S user/usys.S user/_* mkfs/mkfs fs.img
	rm -rf user-flat

-include $(wildcard kernel/*.d user-flat/*.d)

test-lab2 test-lab5: fs.img

.PHONY: test-lab6 test-fs-kernel
test-lab6: all
	$(PYTHON) support/test_lab6.py

test-fs-kernel:
	$(MAKE) clean
	$(MAKE) EXTRA_CFLAGS=-DLAB6_SELFTEST all
	$(PYTHON) support/test_lab6.py --kernel-only
	$(MAKE) clean
	$(MAKE) all
