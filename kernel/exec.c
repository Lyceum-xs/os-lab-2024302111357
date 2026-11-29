#include "types.h"
#include "course_sid.h"
#include "param.h"
#include "memlayout.h"
#include "proc.h"
#include "pagetable.h"
#include "defs.h"
#include "elf.h"
#include "file.h"
#include "stat.h"

int
kexec(const char *name, char *const argv[])
{
  struct proc *p = myproc();
  pagetable_t table = 0;
  struct inode *ip = 0;
  struct elfhdr elf;
  uint64 image_end = 0;
  begin_op();
  ip = namei((char *)name);
  if (!ip) {
    end_op();
    return -1;
  }
  ilock(ip);
  if (ip->type != T_FILE || readi(ip, 0, (uint64)&elf, 0, sizeof(elf)) != sizeof(elf) ||
      elf.magic != ELF_MAGIC || elf.elf[0] != 2 || elf.elf[1] != 1 || elf.elf[2] != 1 ||
      elf.type != 2 || elf.machine != 243 || elf.version != 1 || elf.ehsize != sizeof(elf) ||
      elf.phentsize != sizeof(struct proghdr) || !elf.phnum || elf.phoff > ip->size ||
      (uint64)elf.phnum * sizeof(struct proghdr) > ip->size - elf.phoff)
    goto fail;
  table = uvmcreate((uint64)p->tf);
  if (!table)
    goto fail;
  for (uint i = 0; i < elf.phnum; i++) {
    struct proghdr ph;
    if (readi(ip, 0, (uint64)&ph, elf.phoff + i * sizeof(ph), sizeof(ph)) != sizeof(ph))
      goto fail;
    if (ph.type != ELF_PROG_LOAD)
      continue;
    if (ph.memsz < ph.filesz || ph.vaddr % PGSIZE || ph.vaddr < image_end ||
        ph.vaddr > PHYSTOP - KERNBASE || ph.memsz > PHYSTOP - KERNBASE - ph.vaddr ||
        ph.off > ip->size || ph.filesz > ip->size - ph.off ||
        (ph.flags & ~7U) || !(ph.flags & ELF_PROG_FLAG_READ) ||
        ((ph.flags & ELF_PROG_FLAG_WRITE) && (ph.flags & ELF_PROG_FLAG_EXEC)))
      goto fail;
    if (!ph.memsz)
      continue;
    int perm = PTE_U | PTE_R;
    if (ph.flags & ELF_PROG_FLAG_EXEC)
      perm |= PTE_X;
    if (ph.flags & ELF_PROG_FLAG_WRITE)
      perm |= PTE_W;
    uint64 end = ph.vaddr + ph.memsz;
    for (uint64 va = ph.vaddr; va < end; va += PGSIZE) {
      void *page = kalloc();
      if (!page)
        goto fail;
      if (mappages(table, va, PGSIZE, (uint64)page, perm) < 0) {
        kfree(page);
        goto fail;
      }
      uint64 offset = va - ph.vaddr;
      if (offset < ph.filesz) {
        uint64 n = ph.filesz - offset;
        if (n > PGSIZE)
          n = PGSIZE;
        if (readi(ip, 0, (uint64)page, ph.off + offset, n) != n)
          goto fail;
      }
    }
    image_end = PGROUNDUP(end);
  }
  if (!image_end || elf.entry % 2 || !userpa(table, elf.entry, PTE_X))
    goto fail;
  iunlockput(ip);
  ip = 0;
  end_op();
  uint64 stack_base = image_end + LAB3_GUARD_PAGES * PGSIZE;
  uint64 stack_top = stack_base + USERSTACK * PGSIZE;
  if (uvmgrow(table, stack_base, stack_top) < 0)
    goto fail;

  uint64 sp = stack_top, pointers[MAXARG];
  int argc = 0;
  while (argv && argv[argc]) {
    if (argc >= MAXARG - 1)
      goto fail;
    uint64 len = strlen(argv[argc]) + 1;
    if (len > sp - stack_base)
      goto fail;
    sp = (sp - len) & ~15UL;
    if (sp < stack_base || copyout(table, sp, argv[argc], len) < 0)
      goto fail;
    pointers[argc++] = sp;
  }
  pointers[argc] = 0;
  uint64 pointer_bytes = (argc + 1) * sizeof(uint64);
  if (pointer_bytes > sp - stack_base)
    goto fail;
  sp = (sp - pointer_bytes) & ~15UL;
  if (sp < stack_base || copyout(table, sp, pointers, pointer_bytes) < 0)
    goto fail;

  acquire(&p->lock);
  pagetable_t old = p->pagetable;
  p->pagetable = table;
  p->sz = p->heap_base = stack_top;
  memset(p->tf, 0, sizeof(*p->tf));
  p->tf->epc = elf.entry;
  p->tf->sp = sp;
  p->tf->a1 = sp;
  memset(p->name, 0, sizeof(p->name));
  for (const char *s = name; *s; s++)
    if (*s == '/')
      name = s + 1;
  uint n = strlen(name);
  if (n >= sizeof(p->name))
    n = sizeof(p->name) - 1;
  memcpy(p->name, name, n);
  proc_exec_policy(p);
  release(&p->lock);
  uvmfree(old);
#ifdef LAB5_SELFTEST
  if (!strcmp(name, "echo")) {
    printf("EXECSTACK argc=%d sp=%x argv0=%x argv1=%x sentinel=%x\n",
           argc, sp, pointers[0], argc > 1 ? pointers[1] : 0UL, pointers[argc]);
    for (uint64 addr = sp; addr < stack_top && addr < sp + 64; addr += 8) {
      uint64 value;
      if (copyin(table, &value, addr, sizeof(value)) < 0)
        panic("exec stack snapshot");
      printf("EXECWORD va=%x data=%x\n", addr, value);
    }
  }
#endif
  return argc;
fail:
  if (ip) {
    iunlockput(ip);
    end_op();
  }
  uvmfree(table);
  return -1;
}
