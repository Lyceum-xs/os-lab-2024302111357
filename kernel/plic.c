#include "types.h"
#include "memlayout.h"
#include "riscv.h"
#include "defs.h"

void
plicinit(void)
{
  *(volatile uint32 *)(PLIC_PRIORITY + UART0_IRQ * 4) = 1;
  *(volatile uint32 *)(PLIC_PRIORITY + VIRTIO0_IRQ * 4) = 1;
}

void
plicinithart(void)
{
  int hart = cpuid();
  *(volatile uint32 *)PLIC_SENABLE(hart) |= (1 << UART0_IRQ) | (1 << VIRTIO0_IRQ);
  *(volatile uint32 *)PLIC_SPRIORITY(hart) = 0;
}

int
devintr(void)
{
  uint64 scause = r_scause();

  if (scause == (1ull << 63 | 5)) {
    timerintr();
    return 2;
  }

  if (scause != (1ull << 63 | 9))
    return 0;

  int hart = cpuid();
  int irq = *(volatile uint32 *)PLIC_SCLAIM(hart);
  if (irq == UART0_IRQ) {
    uartintr();
  } else if (irq == VIRTIO0_IRQ) {
    virtio_disk_intr();
  }
  if (irq != 0)
    *(volatile uint32 *)PLIC_SCLAIM(hart) = irq;
  return 1;
}
