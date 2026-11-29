# lab6 验证记录

日期：2026-11-29。学号 2024302111357；说明书 V3（2026-11-11），增量包 v2-20261111。基线 `lab6-start` 为 `2600b54`，前一实验 `lab5-submit` 为 `3770cf6`。测试环境为 RISC-V QEMU virt、单核、128 MiB RAM。

## 实现与个性化参数

实现 FIFO 13 槽缓存、睡眠锁、37 块日志数据区、10 块固定预算，以及 inode、直接/间接块、目录、文件描述符和磁盘 ELF exec。VIRTIO0 与复位 MMIO 已映射，IRQ 1 可完成磁盘请求。普通启动打印 `FS exec /sh from disk PASS`，内核链接输入已移除 userimg。

mkfs 布局实测为 `nmeta 54 (boot, super, log blocks 38, inode blocks 13, bitmap blocks 1) blocks 1946 total 2000`。初始 27 个 inode、266 个已分配块。普通构建启动空闲物理页为 32502；自测构建含额外静态数组，数量可不同，守恒比较在同一次启动内进行。

## 验收矩阵

| 命令 | 实测覆盖与结果 |
| --- | --- |
| `make test-fs-kernel` | PASS；缓存命中只读取一次，FIFO 淘汰块 1936，脏内容落盘；同块五次 log_write 只占一个日志条目、一个额外 pin，提交后最终内容可重读 |
| `make test-lab6` | PASS；fstest 两轮、fsstress、echo、Stage 0–5 热复位及各自第二次启动 |
| `make test-lab1` | PASS；内核 printf 的宿主测试与 UBSan、Banner 原始字节与畸形输入 |
| `make test-lab2` | PASS；空读阻塞、输入缓冲回绕、容量与非法参数 |
| `make test` | PASS；页表权限、badaccess、两次 memcap、跨页访问、fork/exec/OOM 回滚、页守恒和并发 Shell |
| `make test-lab4` | PASS；bench、休眠/kill、stride_test、固定份额与动态改票、页守恒 |
| `make test-lab5` | PASS；zerocopy=1、cowpair=2、echo argv、cowtest、共享页归零与页守恒 |
| `make test-uart` | PASS；课程脚本检查 `BUFSTORM lines=4`，expect 失败数为 0 |
| `make test-kernel` | PASS；物理页分配、映射/扩展 OOM 回滚与受控复制 |
| `make test-sched-kernel` | PASS；名称默认票数、1:2:4 调度、继承、覆盖与 pass 归一化 |
| `make test-cow-kernel` | PASS；引用计数、fork/COW OOM、copyout、kill、真实 argv 栈指针与对齐 |

上面四个内核自测目标顺序运行，会清理磁盘；成功后均恢复普通内核和镜像。macOS 使用 `DEVELOPER_DIR=/Library/Developer/CommandLineTools`，避免系统 Xcode 许可状态影响宿主工具调用。

## 文件系统测试与证据

`user/fstest.c` 覆盖创建/写入/fstat/重读、硬链接及失败回滚、open 后 unlink 继续读写与最后 close 回收、16 KiB 间接块、268 KiB 上限和截断、嵌套路径与非空目录、已删除 cwd 创建拒绝、dup/fork/exec 共享偏移、FD 耗尽时 O_TRUNC 保护、非法描述符、畸形 ELF 回滚，以及复制可执行文件后换名执行。

磁盘写满测试实测写入 1727 个数据块后正常失败，删除所有临时文件后可继续运行。两轮 fstest 结束后，离线解析检查 inode 集合和分配位图集合均与初始镜像完全相同：27 个 inode、266 个块、日志头 n=0。官方 fsstress 保留 f1/f2，因此其后为 29 个 inode、270 个块，目录引用、nlink、直接/间接块归属和位图一致。

原始串口日志位于 [evidence/functional.txt](evidence/functional.txt)、[evidence/stress.txt](evidence/stress.txt) 和 [evidence/kernel-selftests.txt](evidence/kernel-selftests.txt)。测试脚本是 [support/test_lab6.py](../../support/test_lab6.py)，磁盘审计器是 [support/check_fs.py](../../support/check_fs.py)，审计要求已提交日志头清零，所有存活 inode 可达、链接计数吻合、没有重复分配或位图泄漏。

## 崩溃恢复

完整预测、钩子行号和实测见 [crashmap.md](../../doc/lab6/crashmap.md)，机器结果见 [crash-results.json](evidence/crash-results.json)。Stage 0/1/2 启动 n=0、replay=0，保留 OLD-CONTENT；Stage 3/4/5 启动 n=2、replay=1，恢复对应 STAGE-N-COMMITTED。每阶段恢复后均检查实际磁盘文件字节和分配关系，第二次启动 n=0 且整个镜像逐字节不变。

热复位验证发现并修复了 BSS 残留问题：启动汇编在设置栈前主动清空 BSS，派生链接脚本提供边界，start 关闭 S 态中断。该修复让第二次启动按正常进程上下文挂载并恢复日志。课程 crash.c 原文保持不变，单参数 argint 通过编译期兼容头适配本仓库接口。

## 干净导出验收

从已暂存 Git 树 `835ff331afedfa329debd206e579cb68790303e2` 导出到全新目录 `/tmp/os-lab6-release.kcQEv3`，不携带任何编译输出或 fs.img，顺序执行以下命令，全部退出码为 0：

```bash
make -j4
make test-fs-kernel
make test-lab1 test-lab2 test test-lab4 test-lab5 test-lab6 test-uart
```

干净构建无编译警告；用户测试保持上述结果，所有六个断电阶段和第二次启动检查再次通过。保留 [构建输出](evidence/archive-build.txt)、[全量验收输出](evidence/archive-acceptance.txt) 与 [串口测试输出](evidence/uart.txt)。`functional.txt`、`stress.txt`、`kernel-selftests.txt`、六组 crash/reboot 日志均来自这次干净导出。另存 [历史实验内核回归输出](evidence/kernel-regressions.txt)。最终提交在该已验收源码上仅补充文档与本轮证据。

## 源码保留与范围

课程提供的 fs/spinlock/sleeplock/virtio/elf/file/syscall 头、virtio_disk.c、crash.c、user.h、usys.pl、mkfs.c 和三项课程测试保持字节一致。course_sid.h、memlayout.h、riscv.h 及原始链接脚本不修改；前五个实验标签保持原目标。前序 QEMU 测试仅增加真实磁盘挂载，原验收断言保留。

本次验证覆盖课程单核完整块 redo 模型。大 write 可分为多笔事务；未加入一般性孤儿 inode 扫描、真实磁盘 flush/扇区撕裂容错或双核支持。实验0 已补充 [echo hi 的实际磁盘加载图](../lab0/01-echo-hi控制流图.md)，历史 lab0–lab5 验证文档保留原版本背景。
