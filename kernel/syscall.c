#include "types.h"
#include "proc.h"
#include "syscall.h"
#include "pagetable.h"
#include "defs.h"

int
argaddr(int n, uint64 *value)
{
  struct trapframe *tf = myproc()->tf;
  if (n < 0 || n > 2)
    return -1;
  *value = n == 0 ? tf->a0 : n == 1 ? tf->a1 : tf->a2;
  return 0;
}

int
argint(int n, int *value)
{
  uint64 raw;
  if (argaddr(n, &raw) < 0)
    return -1;
  *value = (int)raw;
  return 0;
}

int
argstr(int n, char *buf, int max)
{
  uint64 addr;
  if (max <= 0 || argaddr(n, &addr) < 0)
    return -1;
  return copyinstr(myproc()->pagetable, buf, addr, max);
}

int argint_value(int n)
{
  int value = -1;
  argint(n, &value);
  return value;
}

uint64 sys_fork(void), sys_exit(void), sys_wait(void), sys_read(void);
uint64 sys_write(void), sys_exec(void), sys_getpid(void), sys_sbrk(void);
uint64 sys_pause(void), sys_kill(void), sys_uptime(void);
uint64 sys_schedstat(void), sys_time_rdtime(void), sys_setickets(void);

extern uint64 sys_pmc(void);
uint64 sys_open(void), sys_close(void), sys_fstat(void), sys_dup(void);
uint64 sys_link(void), sys_unlink(void), sys_mkdir(void), sys_chdir(void);
uint64 sys_mknod(void), sys_sync(void), sys_crash_at(void);
static uint64 (*syscalls[28])(void) = {
  [SYS_fork] = sys_fork,
  [SYS_exit] = sys_exit,
  [SYS_wait] = sys_wait,
  [SYS_read] = sys_read,
  [SYS_exec] = sys_exec,
  [SYS_getpid] = sys_getpid,
  [SYS_sbrk] = sys_sbrk,
  [SYS_write] = sys_write,
  [SYS_kill] = sys_kill,
  [SYS_pause] = sys_pause,
  [SYS_uptime] = sys_uptime,
  [SYS_schedstat] = sys_schedstat,
  [SYS_time_rdtime] = sys_time_rdtime,
  [SYS_setickets] = sys_setickets,
  [SYS_pmc] = sys_pmc,
  [SYS_open] = sys_open,
  [SYS_close] = sys_close,
  [SYS_fstat] = sys_fstat,
  [SYS_dup] = sys_dup,
  [SYS_link] = sys_link,
  [SYS_unlink] = sys_unlink,
  [SYS_mkdir] = sys_mkdir,
  [SYS_chdir] = sys_chdir,
  [SYS_mknod] = sys_mknod,
  [SYS_sync] = sys_sync,
  [SYS_crash_at] = sys_crash_at,
};

void
syscall(void)
{
  struct proc *p = myproc();
  uint64 num = p->tf->a7;
  p->tf->a0 = num < sizeof(syscalls) / sizeof(syscalls[0]) && syscalls[num]
    ? syscalls[num]() : (uint64)-1;
}
