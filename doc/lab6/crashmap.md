# lab6-test2：受控断电恢复记录

日期：2026-11-29。预测已在 `lab6-start` 基线保存，以下为逐阶段 QEMU 实测。驱动为原始 `kernel/crash.c`，用户程序为原始 `user/crashtest.c` 和 `user/cat.c`。每个阶段使用全新镜像副本，触发实际热复位后再读取文件，并进行第二次完整启动。

| 断电阶段 | 模拟断电时刻（`log.c` 对应位置） | 重启时日志头 `header.n > 0`？ | `recover_from_log()` 动作 | `cat crashfile` 期望输出 | 你的代码插入位置与实测结果 |
| :---: | :--- | :---: | :--- | :--- | :--- |
| Stage 0 | 新事务开启（`begin_op`）之前 | 否（`n == 0`） | 无未完成提交，不重放 | `OLD-CONTENT` | `crash.c:61–62`，n=0/replay=0；实测 OLD-CONTENT，PASS |
| Stage 1 | `write_log()` 写完前一半日志块 | 否（`n == 0`） | 放弃未提交日志，不重放 | `OLD-CONTENT` | `log.c:119–120`，n=0/replay=0；实测 OLD-CONTENT，PASS |
| Stage 2 | 日志数据块全部落盘、提交标记尚未写入 | 否（`n == 0`） | 放弃未提交日志，不重放 | `OLD-CONTENT` | `commit`，`log.c:129–130`，n=0/replay=0；实测 OLD-CONTENT，PASS |
| Stage 3 | 非零日志头刚落盘、尚未安装原位 | 是（`n > 0`） | 重放全部块并清零日志头 | `STAGE-3-COMMITTED` | `commit`，`log.c:132–133`，n=2/replay=1；实测 STAGE-3-COMMITTED，PASS |
| Stage 4 | `install_trans(0)` 写回前一半原位块 | 是（`n > 0`） | 重放覆盖全部原位块并清零头 | `STAGE-4-COMMITTED` | `log.c:38–39`，n=2/replay=1；实测 STAGE-4-COMMITTED，PASS |
| Stage 5 | 原位全部写回、日志头尚未清零 | 是（`n > 0`） | 幂等重放并清零日志头 | `STAGE-5-COMMITTED` | `commit`，`log.c:135–136`，n=2/replay=1；实测 STAGE-5-COMMITTED，PASS |

提交点是 `log.c:131` 调用的 `write_head()` 中 `log.c:23` 的 bwrite 完成。Stage 0 不经过 log.c：系统调用在进入新事务前立即调用复位驱动，`crash.c:50` 向复位 MMIO 写入 0x7777。Stage 1 和 Stage 4 的中点均为 `(n+1)/2`；本测试事务 n=2，恰好处理完第一个块时复位，恢复路径不会再次触发 Stage 4。

六个阶段恢复后，原始镜像中的文件字节均等于表中字符串加 `\n`，不含 NUL；日志头均已清零，inode/目录/位图归属审计通过。每个阶段第二次启动均为 `LOG recovery n=0 replay=0`，整份磁盘镜像逐字节未变。

证据：[机器可读结果](../../docs/lab6/evidence/crash-results.json)、[阶段0](../../docs/lab6/evidence/crash-0.txt)、[阶段1](../../docs/lab6/evidence/crash-1.txt)、[阶段2](../../docs/lab6/evidence/crash-2.txt)、[阶段3](../../docs/lab6/evidence/crash-3.txt)、[阶段4](../../docs/lab6/evidence/crash-4.txt)、[阶段5](../../docs/lab6/evidence/crash-5.txt)。同目录 `reboot-N.txt` 保存各阶段的第二次启动。

## 操作步骤（针对 `Stage 0` ～ `Stage 5`）

1. 执行 `make clean && make qemu` 启动进入磁盘加载的 `sh>`。
2. 输入 `crashtest <N>`（`N` 依次取 `0`、`1`、`2`、`3`、`4`、`5`）：
   - 程序先创建并完整提交基线文件 `crashfile`（内容为 `OLD-CONTENT`）；
   - 随后触发或武装第 `N` 阶段断电，系统打印 `[crash] injecting power-off at stage N` 并自动热复位重启。
3. 重启回到 `sh>` 后，观察 `LOG recovery n=N replay=R`，再输入 `cat crashfile` 核对上表。这里不要 `make clean`，否则会删除要验证的磁盘。
4. 自动复现全部阶段使用 `make test-lab6`。它在临时目录复制磁盘，输出日志位置，不依赖手工操作时遗留的 crashfile。
