        # qemu -kernel loads the kernel at 0x80000000.
        # Each supported hart gets its own boot stack after BSS is cleared.

#include "course_sid.h"
#include "param.h"
        .section .data
        .balign 4
boot_ready:
        .word   1       # Reloaded by QEMU even on warm reset.
        .section .text
        .globl _entry
_entry:
        csrw    mie, zero
        csrr    a1, mhartid
        li      t0, NCPU
        bgeu    a1, t0, park
        bnez    a1, wait_bss
        # QEMU warm reset preserves RAM outside file-backed ELF data.
        la      t0, kernel_bss_start
        la      t1, kernel_bss_end
clear_bss:
        bgeu    t0, t1, bss_done
        sb      zero, 0(t0)
        addi    t0, t0, 1
        j       clear_bss
bss_done:
        fence   rw, rw
        la      t0, boot_ready
        li      t1, 2
        sw      t1, 0(t0)
        j       boot_stack
wait_bss:
        la      t0, boot_ready
        li      t1, 2
1:
        lw      t2, 0(t0)
        bne     t2, t1, 1b
        fence   rw, rw
boot_stack:
        la      sp, stack0
        li      a0, 1024 * LAB1_STACK_KB
        addi    a1, a1, 1
        mul     a0, a0, a1
        add     sp, sp, a0

        call    start

park:
        wfi
        j       park
