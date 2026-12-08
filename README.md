# OS 实验（lab0-lab6）

学号：2024302111357

本项目是在 RISC-V QEMU 环境下完成的操作系统实验。当前版本启用 SV39 分页，为每个进程建立独立地址空间，支持带参数的 Shell、写时复制 fork、时钟抢占、步长调度、串口输入输出和持久化文件系统。Shell 与其他用户程序均从 `fs.img` 中的 ELF 文件加载。

## 实验内容

- lab0：阅读 xv6 代码，整理 `echo hi` 的执行过程，完成控制流图、数据结构图和时钟中断流程图。
- lab1：完成内核启动、M 态到 S 态切换、UART 轮询输出和基础 `printf`，实现学号 Banner 输出。
- lab2：完成 trampoline 和 trap 处理、系统调用、UART 输入中断、输入缓冲、进程切换以及内嵌用户程序装载。
- lab3：实现物理页分配器、SV39 三级页表、段权限与保护页、受控用户内存拷贝、即时分配的 `sbrk`，以及 `fork` 深拷贝和 `exec` 地址空间替换。
- lab4：引入每进程锁、CPU 调度上下文和标准 `sleep(chan, lk)`，实现 `pause`、`kill`、`schedstat`、`time_rdtime`、`setickets`，按个人参数 `LAB4_POLICY_ID=7` 实现步长调度。
- lab5：将 lab3 的深拷贝 fork 改为 COW 共享与按需分离，实现物理页引用计数、`pmc` 观测、`exec` 参数提取及 16 字节对齐的用户栈。
- lab6：接入 VirtIO 磁盘，实现睡眠锁、FIFO 块缓存、WAL 与六阶段崩溃恢复、inode 和一级间接块、目录和文件描述符，以及从磁盘加载 ELF 的 `exec`。

lab4 默认票数为 `hi=1`、`spin=2`、`sh=4`，其他程序为 1。`setickets(n)` 可覆盖默认值，`fork` 继承票数设置，`exec` 保留显式设置。一个时间片包含两次用户态时钟中断；内核可以响应中断，但不在内核态抢占。

lab5 使用个人参数指定的全局引用数组（方案 1），仅在引用归零时回收物理页。写缺页和内核向用户空间写入均处理 COW；独占页原地恢复写权限。每进程实际复制次数达到 253 时告警一次并继续运行；终止语义为完成当前 COW 后退出。`pmc(0)` 返回启动以来实际复制次数，`pmc(1)` 返回当前引用数大于 1 的物理页数。

lab6 使用 FIFO、13 个缓存槽、37 个日志数据块。`LOG_PIN_CAP=10`、`OP_MAX_BLOCKS=10`，预留 3 个缓存槽供提交和查询使用；本参数组合将文件事务串行化。磁盘为 2000 个 1024 字节块，文件最多 268 KiB。`open/read/write/close/fstat/dup/link/unlink/mkdir/chdir/mknod/sync` 已接通，打开文件被 unlink 后直到最后一次 close 才回收。

## 目录说明

```text
kernel/       内核启动、陷阱、进程、页表、设备与文件系统代码
user/         Shell、磁盘 ELF 用户程序与 fstest
mkfs/         宿主机磁盘镜像制作工具
tests/        系统调用、输入缓冲、内存与调度测试
support/      构建脚本、自动化测试和课程标准测试
docs/lab0/    lab0 图纸和设计笔记
docs/lab1/    启动与 printf 设计、个人边界测试说明
docs/lab2/    write 往返、UART 唤醒图及设计笔记
docs/lab3/    lab3 设计笔记、验证记录及接口规范
docs/lab4/    lab4 设计笔记、验证记录及接口规范
docs/lab5/    COW/exec 设计、验证记录及课程原始规范
docs/lab6/    文件系统设计、验证记录、原始串口证据及课程规范
doc/lab6/     六阶段崩溃预测与实测表
doc/lab0     指向 docs/lab0 的手册路径兼容链接
```

## 编译和运行

需要 RISC-V 裸机工具链（`riscv64-unknown-elf-gcc`、`ld`、`objcopy`、`nm`）、支持 Sstc 的 `qemu-system-riscv64`、Make、Python 3 和 Perl。编译并启动：

```bash
make clean
make -j4
make qemu
```

macOS 若因 Xcode 许可报错，而 Command Line Tools 已安装，可先设置：

```bash
export DEVELOPER_DIR=/Library/Developer/CommandLineTools
```

启动时输出学号 Banner 和首个进程的页表，随后进入 `sh>`。每行输入一个程序名及可选参数（按空格或 Tab 分词，不支持引号），例如：

```text
hi
spin
badecall
bufstorm
badaccess
memcap
bench
alt
stride_test
stride_cases
schededge
zerocopy
cowpair
echo hi
cowtest
fstest
fsstress
crashtest 2
cat crashfile
```

`make` 自动生成内核与真实文件系统镜像。`make qemu` 复用已有且未过期的 `fs.img`，运行期文件可跨重启保留；`make clean` 会删除该镜像及其中的运行期文件。用户 ELF 或 mkfs 输入更新时，下一次构建也会重新制作镜像。`crashtest N` 在阶段 N 自动复位，回到 `sh>` 后再执行 `cat crashfile`；阶段 0–2 应为 `OLD-CONTENT`，阶段 3–5 应为对应的 `STAGE-N-COMMITTED`。

`spin` 持续运行；`vmconcurrent` 启动后台 `spin` 和新的 Shell，可同时观察调度与交互。`alt` 的两个子进程交错输出 A/B 后退出。按 Ctrl-P 重放当前进程（空闲时为初始 Shell）的页表，并显示进程状态、票数、CPU tick、时间片计数和 pass；按 Ctrl-A 后再按 X 退出 QEMU。

## 测试

检查 Banner 格式、前序实验回归与文件系统功能：

```bash
python3 check_expect.py 2024302111357
make test-lab1
make test-lab2
make test
make test-lab4
make test-lab5
make test-lab6
```

`make test` 检查 Banner 原始字节、页表格式与权限、非法访存终止、跨页拷贝、两次内存耗尽、失败路径回滚、空闲页守恒以及 Shell 与 spin 的并发执行。串口和中断日志保存在命令输出的临时目录。

`make test-lab4` 检查官方 bench、A/B 交错输出、休眠和终止边界、官方 stride_test、固定份额与动态改票两个用例，以及 Banner、非法系统调用、非法访存和空闲页守恒。官方 lottery_test 也参与编译，但它适用于策略 3–5，不作为本学号策略的验收测试。

`make test-lab1` 在宿主使用 C 编译器和 UBSan 检查真实内核 printf，并严格验证 Banner 字节与畸形输入；`make test-lab2` 检查空读阻塞、64 字节容量、环形回绕及非法参数。

`make test-lab5` 检查课程 zerocopy、cowpair、echo、自编 cowtest 和 bench。课程两项复制增量实测分别为 1 和 2；cowtest 覆盖多轮交替写、8 个并发子进程、只读保护、255 页复制跨过配额、跨页与非法 argv、最多 31 个参数，以及退出后共享页归零和空闲页守恒。

`make test-lab6` 在独立镜像副本上运行两遍 fstest、官方 fsstress、六个断电阶段和各自的第二次启动，并解析磁盘校验 inode、目录引用、位图和块归属。两遍 fstest 后回到原有的 27 个 inode 和 266 个已分配块。`fstest` 还覆盖最大文件、磁盘耗尽回收、描述符继承、错误 ELF 回滚，以及复制 `/hi` 到新文件名后直接 exec 的磁盘加载验证。

可分别运行策略、休眠、内核边界、课程串口回归和页表观测：

```bash
make test-policy
make test-sleep
make test-sched-kernel
make test-kernel
make test-cow-kernel
make test-fs-kernel
make test-uart
make dump
```

`test-sched-kernel` 临时启用 `LAB4_SELFTEST`，验证三个名称的默认票数、调度次数 1:2:4、大票数、fork 继承、唤醒和 pass 归一化。`test-kernel` 临时启用 `LAB3_SELFTEST`，验证分配器和映射失败回滚。`test-cow-kernel` 临时启用 `LAB5_SELFTEST`，检查引用计数、fork 部分页表 OOM、COW OOM、copyout 隔离、独占页零分配恢复、kill 语义和真实 exec 栈内存。`test-fs-kernel` 临时启用 `LAB6_SELFTEST`，验证缓存命中、FIFO、脏淘汰和五次修改合并为一个日志块。这四个目标会清理并重建镜像，成功后恢复普通内核和镜像；不要与其他构建目标并行执行，若中途失败可用 `make clean && make` 恢复。

`test-uart` 调用课程的 `inject_uart.py`，沿用 lab2 已提交的 `sh>` 提示符兼容调整，并挂载真实 `fs.img`。生成的磁盘和普通临时日志不提交到 Git；lab6 验收用的串口证据以 `.txt` 存在 `docs/lab6/evidence/`。

实现与验证记录：[lab3 设计](docs/lab3/design-notes.md)、[lab3 验证](docs/lab3/verification.md)、[lab4 设计](docs/lab4/design-notes.md)、[lab4 验证](docs/lab4/verification.md)。

本次材料：[前序补齐记录](docs/materials-completion.md)、[lab5 设计](docs/lab5/design-notes.md)、[lab5 验证](docs/lab5/verification.md)、[exec 真实栈与 COW 对照](docs/lab0/02-exec数据结构快照.md)。课程预置源码保持原文；Shell 行末换行由单独的 `sh_input.c` 包装处理，避免改变 exec 参数本身。

lab6 材料：[设计与思考题](docs/lab6/design-notes.md)、[验证记录](docs/lab6/verification.md)、[六阶段恢复表](doc/lab6/crashmap.md)、[echo hi 真实磁盘通路](docs/lab0/01-echo-hi控制流图.md)。lab0–lab5 原有验证记录描述各自提交时的版本。

## 版本标签

```text
lab0-submit
lab1-start
lab1-submit
lab2-start
lab2-submit
lab3-start
lab3-submit
lab4-start
lab4-submit
lab5-start
lab5-submit
lab6-start
lab6-submit
```

各实验可从对应的 `labx-submit` 标签独立导出。前序材料的补充单独提交在 lab4-submit 之后，原标签不移动。lab6 归档命令：

```bash
git archive --format=zip --prefix=os-lab-2024302111357/ -o 提交-lab6-2024302111357.zip lab6-submit
```

当前支持单核与双核、128 MiB RAM 的 QEMU 配置，默认 `make qemu` 使用单核，`make qemu CPUS=2` 启动双核。各核使用独立引导栈、PLIC 上下文和定时器，只有 hart 0 推进全局 ticks。引导屏障位于可重载的 `.data`，支持 QEMU 热复位。

调度器重试被另一核抢走的候选进程；虚拟时钟由叶子锁保护，归一化通过代次转换保持一致。正在其他核运行的进程参与步长进度约束，避免两个计算进程各占一核后丢失 1:3 票数份额。低票数进程超前时允许核暂时空闲，因此此策略优先保持课程的严格比例，并非始终填满所有 CPU。COW 的引用检查、复制和替换在同一个短临界区完成；内核打印与 UART 发送分别加锁，panic 旁路这些锁。

用户 ELF 按虚拟地址 0 链接，加载时区分只读代码与可写数据；内核不再嵌入用户映像。`exec` 最多接收 31 个参数，字符串暂存合计不超过一页，且对齐后的全部参数必须装入一页用户栈；旧测试使用的 `exec(name, NULL)` 仍支持 argc=0。`SBRK_LAZY` 沿用 lab3 的即时分配行为。文件系统使用课程单设备、一级间接块和完整块 redo 日志模型；六阶段 QEMU 复位验证不涵盖真实硬盘扇区撕裂。
