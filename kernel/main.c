#include "course_sid.h"
#include "types.h"
#include "memlayout.h"
#include "riscv.h"
#include "defs.h"
#include "pagetable.h"

/* Nonzero .data is restored before any hart resumes after a warm reset. */
static int started = 1;

static void
banner(void)
{
  const char text[] = "oslab sid=2024302111357 mod97=0x32\n";
  const char *p;
  for (p = text; *p; p++) {
    uartputc_sync(*p);
    if (LAB1_BANNER_PROTOCOL == 1)
      uartputc_sync('.');
  }
}

void
main(void)
{
  if (cpuid() != 0) {
    while (__atomic_load_n(&started, __ATOMIC_ACQUIRE) != 2)
      ;
    kvminithart();
    trapinithart();
    plicinithart();
    scheduler();
  }
  banner();
  consoleinit();
  trapinit();
  kinit();
#ifdef LAB3_SELFTEST
  vmselftest();
#endif
#ifdef LAB5_SELFTEST
  cowselftest();
#endif
  kvminit();
  kvminithart();
  plicinit();
  plicinithart();
  procinit();
  binit();
  iinit();
  fileinit();
  virtio_disk_init();
#ifdef LAB4_SELFTEST
  schedselftest();
#endif
  userinit();
  __atomic_store_n(&started, 2, __ATOMIC_RELEASE);
  scheduler();
}
