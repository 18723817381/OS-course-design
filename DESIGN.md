# proj5-xv6 设计实现文档

重庆理工大学 · 队伍 `T2026116609914303`（层序寻道）· 赛题 `proj5`

## 1. 项目概述与完成情况

基于 MIT 6.1810 / xv6-labs-2023（RISC-V 版 xv6），完成 3 个必做实验、2 个选做实验、1 项自研扩展，并对同一目标给出两种实现思路的比较。

| 要求 | 完成情况 |
| --- | --- |
| 必做实验 util、syscall、pgtbl | 全部完成，`make grade` 满分 |
| 选做实验 2 个（至少 1 个内存/并发方向） | traps + cow（cow 为内存方向） |
| 自研扩展 1 项（设计说明 + 测试方法） | 静态 / 带老化动态优先级调度器，附 priotest、agetest |
| 方案比较 | 静态优先级 vs 动态老化优先级；惰性 COW vs fork 立即全量复制 |

## 2. 环境与代码组织

Windows + Docker，QEMU 8.2.2 / GDB 15.1 / Python 3.12.3，RISC-V 交叉编译。xv6 启动链路为 `entry.S` → `start()`（设置栈与页表）→ `main()`（初始化各内核子系统）→ `scheduler()`；`main()` 调用 `kvmmake` 建立 Sv39 三级内核页表，trampoline 页负责用户态与内核态切换。

各实验在开发阶段使用独立分支以避免互相覆盖，最终成果合并至 `master` 分支。改动落点集中在 `kernel/`、`user/`、`Makefile`、`conf/lab.mk` 与评分脚本。

## 3. 五个实验的实现

### 3.1 util（用户态工具，提交 1d1f1f2）

`sleep` 解析命令行参数调用 sleep 系统调用；`pingpong` 用 pipe + fork 实现父子进程双向通信；`primes` 以多级管道实现素数筛，每级子进程筛除当前最小素数的倍数；`find` 递归遍历目录树并用 readdir 逐项匹配；`xargs` 组装 exec 参数并 fork 执行；`time` 记录起止时间戳统计命令耗时。

### 3.2 syscall（系统调用，提交 15f8f3c）

`trace` 按掩码追踪指定系统调用，命中时打印系统调用号与进程号；`sysinfo` 统计空闲内存字节数与存活进程数，通过用户态传入的结构体返回。改动需五处同步：`user/usys.pl`、`syscall.h`、`syscall.c`、`proc.c`、`sysproc.c`，漏一处即命令不存在或 panic。

### 3.3 pgtbl（三级页表，提交 322166d）

`ugetpid` 在进程创建时把物理页映射到用户地址 USYSCALL，用户直接读取 pid，省去每次 ecall 陷入内核；`vmprint` 遍历 Sv39 三级页表逐级打印叶子页项；`pgaccess` 扫描页面 PTE 的访问位返回被访问过的页号。共享页对用户只读（`PTE_R | PTE_U`，不带 `PTE_W`），防止用户态篡改内核数据。

### 3.4 traps（异常与定时报警）

`backtrace` 沿栈帧 fp 链逐级返回调用者地址；`sigalarm` / `sigreturn` 每执行指定 tick 触发一次用户态报警函数，完成后恢复现场继续原程序。约束：trapframe 字段偏移必须与 `trampoline.S` 中的偏移常量一致，否则返回用户态后寄存器错乱。RISC-V 整数参数按 a0、a1、a2… 传递，编译器内联会消除调用，需在反汇编中定位寄存器与栈帧。

### 3.5 cow（写时复制 fork，内存方向，提交 63a31bc）

fork 时去掉 `PTE_W`、标记 `PTE_COW`，父子进程共享物理页并增加引用计数；任一方写入触发缺页，`cow_alloc` 分配新页拷贝、恢复可写权限并更新当前进程页表，旧页引用计数减一；最后一个引用释放时才真正 kfree，避免页泄漏或重复释放。

## 4. 自研扩展：优先级调度器

### 4.1 设计目标与接口

在 xv6 原有轮转调度之上加入优先级调度，支持静态优先级与带老化的动态优先级两种策略，防止低优先级进程饥饿。

- 新增系统调用 `sys_setpriority(31)`：设置进程静态优先级；`sys_setschedpolicy(32)`：切换静态 / 动态调度策略。
- 宏：`DEFAULT_PRIORITY = 5`、`MAX_PRIORITY = 31`、`MIN/MAX_DYN_PRIORITY = 0/31`、`AGING_QUANTUM` / `CPU_QUANTUM`（老化升级与占用降级阈值）。
- `proc.h` 中 `struct proc` 新增 `priority`（静态基础优先级）、`dyn_priority`（动态有效优先级）、`wait_count` / `cpu_count`（等待与占用计数）。

### 4.2 scheduler() 流程

1. 扫描就绪队列选出有效优先级最高的 RUNNABLE 进程；
2. 同优先级从上次调度位置继续环形轮转，保证公平；
3. 动态方案：等待超过 `AGING_QUANTUM` 的进程提升 `dyn_priority`；
4. 动态方案：连续占用达到 `CPU_QUANTUM` 的进程降低 `dyn_priority`。

静态模式仅比较 `priority`；动态模式比较 `dyn_priority`。改动集中在 `proc.h`、`proc.c`、`syscall.c`、`syscall.h`、`user/usys.pl`。多核访问进程列表需持锁，实现时先单 CPU 定位逻辑错误，回归基础实验后再验证多核。

### 4.3 测试方法

- `priotest.c`：创建不同优先级进程，通过 setpriority 设置，验证静态模式下高优先级进程先完成；实测 3 个 HIGH(prio=10) 先于 3 个 LOW(prio=1) 完成，输出 `priotest: PASS`。
- `agetest.c`：在静态与动态两种策略下运行相同负载，统计「LOW 第一次拿到 CPU 时还剩几个 HIGH 未完成」并打印差值与 finish 顺序；实测动态方案下低优先级插队数 3 > 静态 2，`PASS`。

## 5. 测试与验证

官方评分脚本 `make grade` 逐实验运行测试用例，辅以用户态验证程序 priotest、agetest、alarmtest、cowtest、pgtbltest、trace、sysinfotest。

| 实验 / 程序 | 验证目标 | 结果 |
| --- | --- | --- |
| util | 官方测试用例 | 100 / 100 |
| syscall | trace / sysinfo | 40 / 40 |
| cow | 写时复制正确性 | 110 / 110 |
| pgtbl | 三级页表与访问位检测 | 46 / 46 |
| traps | 报警恢复与栈回溯 | 95 / 95 |
| priotest / agetest | 静态先后与静态/动态差异 | 均 PASS |

五个实验合计 391 分，全部通过。

## 6. 方案比较

| 维度 | 静态优先级 | 带老化动态优先级 |
| --- | --- | --- |
| 实现复杂度 | 只需比较固定 priority | 需维护 wait_count / cpu_count 与动态升降级 |
| 饥饿问题 | 低优先级可能长期得不到调度 | 老化升级缓解饥饿 |
| 实时性 | 高优先级响应稳定 | 高优先级仍优先，低优先级等待够了可插队 |
| 额外开销 | 几乎无 | 每次调度更新动态优先级，开销略高 |

结论：保留两套策略可切换，静态追求简单稳定，动态以少量维护开销换取公平性。补充对照：COW 惰性复制 vs fork 立即全量复制，是以缺页处理换取 fork 时延与内存占用。

## 7. 遇到的问题与解决方法

- 新增系统调用需五处同步注册，漏一处即命令不存在或 panic：先在 syscall.c 的调用表注册，再补全 usys.pl 与头文件。
- trapframe 字段偏移与 trampoline.S 常量不一致会导致返回用户态后寄存器错乱：按汇编偏移常量核对结构体布局。
- COW 引用计数处理不当会造成页泄漏或重复释放：fork 时父子各加一次引用，最后一个引用才 kfree；缺页路径只改写当前进程页表。
- 多实验并行开发时评分输出互相污染：修改 Makefile 支持一次 `make grade` 汇总全部实验并修复跨实验输出污染（提交 8dc6915）。
- 多核调度访问进程列表的竞态：先单 CPU 定位逻辑错误，回归基础实验后再验证多核。

## 8. 功能 / 性能 / 创新性分析

- 功能：覆盖用户态工具、系统调用、Sv39 三级页表、异常与定时报警、写时复制 fork 五个层次，并在调度器上扩展静态 / 动态两套策略。
- 性能：`ugetpid` 共享页避免每次取 pid 陷入内核；COW 以缺页换取 fork 时延与内存占用；动态老化以每次调度的少量维护开销换取低优先级防饥饿。
- 创新性：自研优先级调度与老化机制，并提供 priotest / agetest 两个可复现的对比测试；与 xv6 原生轮转调度相比，可按优先级区分响应顺序；与静态优先级方案相比，动态方案让低优先级进程在高优先级结束前获得 CPU。
- 对比分析基线：xv6 原生轮转调度（本仓库基础版本）与第 6 节中同一扩展目标的两种实现。

## 9. 代码来源与增量贡献说明

- 基础版本：MIT 6.1810 `xv6-labs-2023`，仓库 `origin` 指向 `eecsmap/xv6-labs-2023` 镜像；各实验框架、评分脚本与测试用例属于非本队来源。
- 本队增量贡献：五个实验的完整实现（util / syscall / pgtbl / traps / cow）、`Makefile` 一次汇总评分与跨实验输出污染修复（提交 8dc6915）、自研静态 / 带老化动态优先级调度器及 setpriority / setschedpolicy 系统调用、priotest / agetest 验证程序、answers-*.txt 问答与 GDB 调试记录、本设计文档与 README。
- 提交历史（本地共 38 个提交）按功能迭代组织，可逐条追溯开发过程。

## 10. AI 工具使用声明

### 10.1 工具与模型

- 工具：**CodeBuddy**（IDE 内 AI 编码助手 / 编程智能体，具备文件编辑、终端执行、资料检索能力）。
- 模型：**腾讯混元 Hy**（模型 ID `hy4std`，600K 上下文、高推理强度；见 IDE 模型偏好记录 `chat-model-preferences.json`）。
- 使用期间：2026 年 12 月 2 日 — 12 月 25 日。

### 10.2 使用场景与 AI 工具成果

1. **实验环境与分支管理**：Docker / QEMU / RISC-V 环境排障、`conf/lab.mk` 实验配置切换、拉取 syscall 并切出 cow 分支、重命名分支、合并 syscall 与 cow 分支到 util；对应会话「拉取 syscall 并新建 cow 分支」「重命名分支并完成 COW 实验」「合并 syscall 和 cow 分支到 util」等。
2. **实验代码理解与实现辅助**：在 `kernel/kalloc.c`（COW 页引用计数）、`Makefile`（一次 `make grade` 汇总全部实验、修复跨实验输出污染）等文件的分析与修改过程中提供结对编程辅助；对应会话「[image] 完成这个实验」「[image] 步骤 1：先解除当前卡顿…」及文件改动台账。
3. **扩展方向调研与设计讨论**：会话「实验拓展任务方向建议」提供候选方向；最终由本队确定并自行设计实现静态 / 带老化动态优先级调度器及 setpriority / setschedpolicy 系统调用。
4. **报告与答辩材料**：按模板完成 xv6 课设报告、整理答辩 PPT 内容（会话「按模板完成 xv6 课设报告」）。
5. **比赛提交与文档**：编写本设计文档、`README.md` 与比赛提交文档，配置 GitLab 远端、推送代码（初版推至 `util`，后按比赛平台归档要求建立 `master` 分支并设为默认分支）、排查凭据与可见性设置、整理提交步骤与评分自评（会话「上传 xv6 代码及比赛提交说明」）；对应提交 `c4299ac` 与本次声明提交。

### 10.3 本队独立完成与验证

赛题方案设计、内核代码编写、调试与测试由本队完成：五个实验的 `make grade` 实测合计 391 分，priotest / agetest、GDB 调试记录与 answers-*.txt 问答均为本队在开发环境中实测、撰写；AI 输出均经本队审阅、修改与验证后方才采纳，未直接复制 AI 生成代码作为未经验证的作品。

### 10.4 与 AI 工具的交互记录

- CodeBuddy IDE 会话历史共 12 个会话（2026-12-02 至 2026-12-25），其中与本项目直接相关的代表性会话：「[image] 完成这个实验」(12-02)、「重命名分支并完成 COW 实验」(12-15)、「拉取 syscall 并新建 cow 分支」(12-15)、「实验拓展任务方向建议」(12-16)、「合并 syscall 和 cow 分支到 util」(12-16)、「按模板完成 xv6 课设报告」(12-22)、「上传 xv6 代码及比赛提交说明」(12-25)。
- 交互记录保存在 IDE 会话历史与本地会话数据库 `~/.codebuddy/codebuddy.db`：`conversations` 表记录会话标题、时间与轮次，`file_change_ledger` 表记录每次文件改动的前后摘要（含 `kernel/kalloc.c`、`Makefile`、`conf/lab.mk`、`README.md`、`DESIGN.md` 等），可按需导出供组委会核查。
- 本次提交的 commit message 中亦声明 AI 工具使用情况；答辩 PPT 中的 AI 工具单独章节由队伍按本声明内容补充，保持与设计文档、开发文档、commit 记录一致。
