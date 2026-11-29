# lab6 原始验证证据

日期：2026-11-29。日志由真实构建、QEMU 串口和自动测试生成，未手工补写 PASS。串口原始文本保留回车和提示符尾随空格；结尾 `QEMU: Terminated` 表示测试脚本主动结束该次虚拟机。

| 文件 | 内容 |
| --- | --- |
| `archive-build.txt` | 全新 Git 导出目录的完整构建输出 |
| `archive-acceptance.txt` | 同一目录的 lab1–lab6 与 UART 全套验收结果 |
| `functional.txt` | 普通内核连续两遍 fstest 及空闲页观测 |
| `stress.txt` | 官方 fsstress 和 echo hi |
| `kernel-selftests.txt` | LAB6_SELFTEST 下的 BIOTEST、LOGTEST 及两遍 fstest |
| `crash-0.txt` 至 `crash-5.txt` | 武装/触发断电、真实热复位、恢复判定及 cat 内容 |
| `reboot-0.txt` 至 `reboot-5.txt` | 各阶段恢复后的第二次完整启动 |
| `crash-results.json` | 六阶段机器结果；脚本同时检查镜像字节和分配不变式 |
| `kernel-regressions.txt` | 实验3、4、5内核自测及恢复普通构建的完整输出 |
| `uart.txt` | 课程输入风暴脚本的串口记录 |

复现方式与测试边界见 [verification.md](../verification.md)。大型 QEMU 中断日志和测试镜像保留在运行时输出的临时目录，不放入源码归档。
