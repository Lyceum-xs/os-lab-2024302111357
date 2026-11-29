# echo hi：lab6 的真实磁盘通路

补充日期：2026-11-29。原 lab0 的三张 SVG 保留为参考 xv6 阅读记录；本图对应本仓库 lab6 实现，Shell 提示符为 `sh>`，初始进程直接启动 `/sh`。

```mermaid
flowchart TD
  A[UART 输入 echo hi] --> B[uartintr / consoleintr]
  B --> C[唤醒 consoleread / sys_read]
  C --> D[sh 分词并 fork]
  D --> E[父进程 wait]
  D --> F[子进程 exec echo argv]
  F --> G[ecall / uservec / usertrap / syscall]
  G --> H[sys_exec 复制路径与参数]
  H --> I[kexec begin_op / namei / ilock]
  I --> J[readi / bmap / bread]
  J --> K{缓存命中}
  K -->|是| N[读取 ELF 头、程序表和段数据]
  K -->|否| L[virtio_disk_rw 提交读请求并 sleep]
  L --> M[IRQ 1 / devintr / virtio_disk_intr / wakeup]
  M --> N
  N --> O[建立新页表与段权限 / iunlockput / end_op]
  O --> P[保护页与 argv 栈 / 切换映像 / 释放旧页表]
  P --> Q[userret / sret / echo main]
  Q --> R[write 1 / sys_write / filewrite]
  R --> S[FD_DEVICE / consolewrite / UART 输出 hi]
  S --> T[exit 关闭文件 / 释放 cwd / 唤醒父进程]
  T --> E
  E --> U[wait 回收子进程 / sh 提示符]
```

`namei("echo")` 从当前 cwd 逐级查目录，在根目录时与 `/echo` 指向同一 inode。目录和 inode 自身也通过块缓存访问磁盘；上图的 readi 同时代表解析目录及加载程序内容的实际数据路径。缓存命中不发 VirtIO 请求，未命中才等待外部中断。

首个 `/sh` 由 `proc.c:forkret` 在释放进程锁、开启中断后执行：先 `fsinit` 读取超级块并恢复 WAL，再绑定根目录和 fd 0/1/2，最后 `kexec("/sh", argv)`。`main` 只做锁、缓存和驱动初始化，没有可睡眠的文件读取。

`exec.c:kexec` 对磁盘 ELF 做头、段与入口校验，把文件字节经 `readi` 送入新分配的物理页，BSS 保持零值；复用 lab5 的 16 字节对齐 argv 栈。RX 代码页与 RW 数据页分开，两个 guard 页仍按 lab3 约定不映射。参数通过 a0=argc、a1=argv 返回用户态，失败时旧进程映像继续有效。

fd 1 是控制台设备，因此 echo 输出经过 filewrite 的设备分支，不进入普通文件日志事务；写普通磁盘文件才走 inode、分块事务与 WAL。fork/dup 共享 file 及偏移，exec 保留文件表。exit 在可睡眠的进程上下文释放文件引用，再进入等待/回收流程。

实现入口：[exec.c](../../kernel/exec.c)、[fs.c](../../kernel/fs.c)、[bio.c](../../kernel/bio.c)、[virtio_disk.c](../../kernel/virtio_disk.c)、[plic.c](../../kernel/plic.c)、[proc.c](../../kernel/proc.c)。证据见 [实验6验证记录](../lab6/verification.md)：`echo hi`、复制 `/hi` 后换名 exec、六阶段重启均已实测。
