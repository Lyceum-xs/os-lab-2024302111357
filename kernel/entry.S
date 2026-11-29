        # qemu -kernel loads the kernel at 0x80000000.
        # Hart 0 uses the boot stack; secondary harts stay parked.

#include "course_sid.h"
        .section .text
        .globl _entry
_entry:
        csrw    mie, zero
        csrr    a1, mhartid
        bnez    a1, park
        # QEMU warm reset preserves RAM outside file-backed ELF data.
        la      t0, kernel_bss_start
        la      t1, kernel_bss_end
clear_bss:
        bgeu    t0, t1, bss_done
        sb      zero, 0(t0)
        addi    t0, t0, 1
        j       clear_bss
bss_done:
        la      sp, stack0
        li      a0, 1024 * LAB1_STACK_KB
        addi    a1, a1, 1
        mul     a0, a0, a1
        add     sp, sp, a0

        call    start

park:
        wfi
        j       park
