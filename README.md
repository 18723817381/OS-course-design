# proj5-xv6：xv6 内核实验与扩展

重庆理工大学 · 队伍 ID `T2026116609914303` · 队名「层序寻道」· 赛题 `proj5`

## 成果与分支

最终成果集中在 `master` 分支（本仓库默认分支），已合并 `util`、`syscall`、`pgtbl`、`traps`、`cow` 五个实验改动与自研优先级调度扩展，提交历史可逐条追溯。

- 设计实现文档（设计思路、实现描述、测试与对比分析）：[DESIGN.md](DESIGN.md)
- xv6 原版说明：`README`

## 环境

Windows + Docker 容器内编译运行，镜像构建文件见根目录 `Dockerfile`；QEMU 8.2.2、GDB 15.1、Python 3.12.3，RISC-V 交叉编译，单内核镜像启动。

## 构建与运行

```bash
make qemu     # 编译并启动 xv6 至 shell
make grade    # 运行官方评分脚本
```

`conf/lab.mk` 中的 `LAB` 可切换单实验评分；仓库内 Makefile 支持一次 `make grade` 汇总全部实验。GDB 调试配置见 `.gdbinit.tmpl-riscv`，各实验的问答题答案见 `answers-*.txt`。

## 评分实测

| 实验 / 程序 | 结果 |
| --- | --- |
| util | 100 / 100 |
| syscall | 40 / 40 |
| pgtbl | 46 / 46 |
| traps | 95 / 95 |
| cow | 110 / 110 |
| priotest / agetest | 均 PASS |

合计 391 分，详见 DESIGN.md「测试与验证」。
