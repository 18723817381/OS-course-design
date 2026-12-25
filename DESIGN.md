# proj5-xv6 设计实现文档

重庆理工大学 · 队伍 `T2026116609914303`（层序寻道）· 赛题 `proj5`

---

## 1. 目标描述

本项目以 MIT 6.1810 / `xv6-labs-2023`（RISC-V 版 xv6）为基础，面向「xv6 内核实验与扩展」赛题，目标是：

1. 在 Windows + Docker 环境下搭建可复现的 RISC-V 交叉编译与 QEMU 运行/调试环境；
2. 完成 3 个必做实验（util、syscall、pgtbl）与 2 个选做实验（traps、cow，其中 cow 为内存方向），官方 `make grade` 全部通过；
3. 自主设计并实现 1 项内核扩展——静态 / 带老化动态优先级调度器，给出设计说明、测试方法以及两种实现思路的方案比较；
4. 形成完整的设计实现文档、问答记录、测试证据与可归档的公开 GitLab 仓库（`master` 分支），满足比赛提交要求。

| 要求 | 完成情况 |
| --- | --- |
| 必做实验 util、syscall、pgtbl | 全部完成，`make grade` 满分（100 / 40 / 46） |
| 选做实验 2 个（至少 1 个内存/并发方向） | traps + cow（cow 为内存方向，95 / 110） |
| 自研扩展 1 项（设计说明 + 测试方法） | 静态 / 带老化动态优先级调度器，附 `priotest`、`agetest` |
| 方案比较 | 静态优先级 vs 带老化动态优先级；惰性 COW vs fork 立即全量复制 |
| 五个实验合计 | 391 / 391，扩展 `priotest` / `agetest` 均 PASS |
| 比赛仓库 | Public，`master` 为默认分支，含 Dockerfile、README、DESIGN 与全部源码 |

---

## 2. 比赛题目分析和相关资料调研

### 2.1 题目分析

赛题属于内核实现类（L4 挑战），要求在完成 MIT 6.1810 基础实验之上做自主扩展，并提交「方案比较」。任务书明确：

- 必做：util（用户态工具）、syscall（系统调用追踪）、pgtbl（页表与打印页表）；
- 选做：从 traps、cow 等中任选 2 个，至少 1 个属于内存或并发方向，本队选择 traps + cow；
- 扩展：自主设计并实现 1 项，如优先级调度、mmap 或资源统计接口，须给出设计说明与测试方法；
- 报告：必须包含「方案比较」，针对同一扩展目标给出两种思路并说明取舍；
- 交付分档：基础档要求 3 个必做实验 `make grade` 全过并能解释内核改动路径；进阶档要求 5 个实验通过 + 1 项扩展 + 现场改动内核行为并验证。

对应到比赛提交要求：项目仓库需改为 Public、推荐命名 `projXX-Y`、描述填高校/队伍 ID/队名/选题编号，仅用 HTTPS 推拉代码，平台归档 `master` 分支，文档为 PDF 或 Markdown（在 README 中给出链接），另建议附 10–30 分钟演示视频（百度网盘链接写入文档）。

### 2.2 相关资料调研

- **课程与教材**：MIT 6.1810 课程主页、xv6 book（riscv-rev1 及以上），重点阅读第 1–3 章（启动、页表、陷阱）及调度相关章节。
- **源码与评分框架**：`xv6-labs-2023` 官方仓库、`grade-lab-*` 与 `gradelib.py`，据此确定各实验的探测点、输出格式与 PTE 期望值。
- **RISC-V 特权规范**：Sv39 三级页表（`9+9+9+12` 位 divisions）、PTE 低位的 V/R/W/X/U 与 A 位（bit 6）、`sfence.vma`、`trampoline.S` 与 trapframe 偏移约定、帧指针 `s0` 栈帧布局。
- **工具链与环境**：课程任务书与目录内 `README.md`、`Dockerfile`；官方 `mit6828/xv6-labs-2023` 镜像已下架，改用本地自建 `xv6-2023:latest`（Ubuntu 24.04 + `gcc-riscv64-linux-gnu` + `qemu-system-misc` + `gdb-multiarch` + `python3`），并封装 `xv6.bat` 提供 `xv6 lab / clean / qemu / grade / save` 等命令。

---

## 3. 系统框架设计

### 3.1 总体架构与启动链路

系统分层如下：

```text
用户态       用户程序（sh / ls / pgtbltest / alarmtest / cowtest / priotest / agetest ...）
             usys.S → ecall
             ─────────── 用户/内核边界 ───────────
陷入与返回   trampoline.S ⇄ usertrap() / kerneltrap() → syscall() → sys_*
             sigreturn() 恢复用户现场
内核态       进程与调度 proc.c/scheduler() ｜ 虚拟内存 vm.c/Sv39 ｜ 陷阱处理 trap.c ｜ 文件系统 fs.c/bio.c
硬件层       QEMU RISC-V：UART · Timer · PLIC · VirtIO Disk · 物理内存
```

启动链路：`entry.S`（机器模式入口）→ `start()`（设置栈与页表）→ `main()`（初始化各内核子系统；调用 `kvmmake` 建立 Sv39 三级内核页表）→ `scheduler()`（进程调度与切换）。`trampoline` 页负责用户态与内核态之间的切换。

代码组织：开发阶段每个实验独立分支，避免互相覆盖；最终成果合并至 `master` 分支。改动落点集中在 `kernel/`、`user/`、`Makefile`、`conf/lab.mk` 与评分脚本。

### 3.2 五个实验的设计与实现

#### 3.2.1 util（用户态工具，提交 `1d1f1f2`）

`sleep` 解析命令行参数调用 sleep 系统调用；`pingpong` 用 pipe + fork 实现父子进程双向通信；`primes` 以多级管道实现素数筛，每级子进程筛除当前最小素数的倍数；`find` 递归遍历目录树并用 `readdir` 逐项匹配；`xargs` 组装 exec 参数并 fork 执行；`time` 记录起止时间戳统计命令耗时。

#### 3.2.2 syscall（系统调用，提交 `15f8f3c`）

`trace` 按掩码追踪指定系统调用，命中时打印系统调用号与进程号；`sysinfo` 统计空闲内存字节数与存活进程数，通过用户态传入的结构体返回。改动需五处同步：`user/usys.pl`、`syscall.h`、`syscall.c`、`proc.c`、`sysproc.c`，漏一处即命令不存在或 panic。问答见 `answers-syscall.txt`。

#### 3.2.3 pgtbl（三级页表，提交 `322166d`）

- `ugetpid`：`allocproc` 中分配物理页并写入 pid，`proc_pagetable` 将其映射到用户地址 `USYSCALL`，权限 `PTE_R | PTE_U`（用户只读，不带 `PTE_W`），用户态直接读 `u->pid`，省去每次 `ecall`；`exec` 复用同一物理页，`freeproc` 中 `kfree`。
- `vmprint`：`vm.c` 中递归 `vmprint_walk` 遍历有效 PTE，按层级缩进打印索引、PTE 值与物理地址；`exec.c` 对 `pid == 1` 调用，启动时即可观察 init 进程页表。
- `pgaccess`：`sys_pgaccess` 用 `walk` 找到各页 PTE，检查第 6 位 `PTE_A`，置位则写入 32 位掩码并清除该位；最多扫描 32 页，结束后 `sfence_vma` 刷新 TLB，再 `copyout` 回用户缓冲区。
- 配套修复 `user/user.ld`：用 `PHDRS` 将代码段设为 R|X、数据段设为 R|W，避免本机 GNU 工具链合并成 RWE 段。问答见 `answers-pgtbl.txt`。

#### 3.2.4 traps（异常与定时报警，提交 `2409eef`）

- RISC-V 汇编问答：整数参数按 a0/a1/a2… 传递；编译器内联消除 `f`/`g` 调用；`printf` 地址 0x630；`jalr` 返回后 `ra = 0x38`；小端序输出 `He110 World`；参数不足时 `y` 为未定义值。见 `answers-traps.txt`。
- `backtrace`：`riscv.h` 增加 `r_fp()` 读 `s0`；`printf.c` 沿 `fp-8`（返回地址）、`fp-16`（调用者 fp）遍历，用 `PGROUNDDOWN(fp)` 判断是否仍在同一内核栈页；在 `sys_sleep` 与 `panic` 中调用。
- `sigalarm` / `sigreturn`：`proc.h` 增加 `alarm_interval`、`alarm_handler`、`alarm_ticks`、`alarm_going`、`alarm_tf`；`usertrap` 定时器中断中递减计数，归零时备份 trapframe、置 `going`、把 `epc` 改为 handler；`sys_sigreturn` 恢复现场、清 `going`、重装计数，并单独保存 `a0` 以防返回值覆盖被中断现场的 `a0`。约束：trapframe 字段偏移必须与 `trampoline.S` 常量一致。

#### 3.2.5 cow（写时复制 fork，内存方向，提交 `63a31bc`）

fork 时去掉 `PTE_W`、标记 `PTE_COW`，父子进程共享物理页并增加引用计数；任一方写入触发缺页，`cow_alloc` 分配新页拷贝、恢复可写权限并更新当前进程页表，旧页引用计数减一；最后一个引用释放时才真正 `kfree`，避免页泄漏或重复释放。

### 3.3 自研扩展：优先级调度器

#### 3.3.1 设计目标与接口

在 xv6 原有轮转调度之上加入优先级调度，支持静态优先级与带老化的动态优先级两套策略，防止低优先级进程饥饿。

- 新增系统调用 `sys_setpriority(31)`：设置进程静态优先级；`sys_setschedpolicy(32)`：切换静态 / 动态调度策略。
- 宏：`DEFAULT_PRIORITY = 5`、`MAX_PRIORITY = 31`、`MIN/MAX_DYN_PRIORITY = 0/31`、`AGING_QUANTUM` / `CPU_QUANTUM`。
- `proc.h` 中 `struct proc` 新增 `priority`（静态基础优先级）、`dyn_priority`（动态有效优先级）、`wait_count` / `cpu_count`（等待与占用计数）。

#### 3.3.2 `scheduler()` 流程

1. 扫描就绪队列选出有效优先级最高的 RUNNABLE 进程；
2. 同优先级从上次调度位置继续环形轮转，保证公平；
3. 动态方案：等待超过 `AGING_QUANTUM` 的进程提升 `dyn_priority`；
4. 动态方案：连续占用达到 `CPU_QUANTUM` 的进程降低 `dyn_priority`。

静态模式仅比较 `priority`，动态模式比较 `dyn_priority`。改动集中在 `proc.h`、`proc.c`、`syscall.c`、`syscall.h`、`user/usys.pl`。

#### 3.3.3 验证程序

- `priotest.c`：创建不同优先级进程，验证静态模式下高优先级先完成；实测 3 个 HIGH(prio=10) 先于 3 个 LOW(prio=1) 完成，输出 `priotest: PASS`。
- `agetest.c`：在静态与动态策略下运行相同负载，统计「LOW 第一次拿到 CPU 时还剩几个 HIGH 未完成」；实测动态方案下低优先级插队数 3 > 静态 2，`PASS`。

#### 3.3.4 方案比较（任务书必选）

| 维度 | 静态优先级 | 带老化动态优先级 |
| --- | --- | --- |
| 实现复杂度 | 只需比较固定 `priority` | 需维护 `wait_count` / `cpu_count` 与动态升降级 |
| 饥饿问题 | 低优先级可能长期得不到调度 | 老化升级缓解饥饿 |
| 实时性 | 高优先级响应稳定 | 高优先级仍优先，低优先级等待够了可插队 |
| 额外开销 | 几乎无 | 每次调度更新动态优先级，开销略高 |

结论：保留两套策略可切换，静态追求简单稳定，动态以少量维护开销换取公平性。补充对照：COW 惰性复制 vs fork 立即全量复制，是以缺页处理换取 fork 时延与内存占用。

### 3.4 功能、性能与创新性分析

- **功能**：覆盖用户态工具、系统调用、Sv39 三级页表、异常与定时报警、写时复制 fork 五个层次，并在调度器上扩展静态 / 动态两套策略。
- **性能**：`ugetpid` 共享页避免每次取 pid 陷入内核；COW 以缺页换取 fork 时延与内存占用；动态老化以每次调度的少量维护开销换取低优先级防饥饿。
- **创新性**：自研优先级调度与老化机制，并提供 `priotest` / `agetest` 两个可复现的对比测试；相比 xv6 原生轮转调度可按优先级区分响应顺序，相比纯静态方案可让低优先级进程在高优先级结束前获得 CPU。

---

## 4. 开发计划

| 阶段 | 时间 | 计划内容 | 交付物 |
| --- | --- | --- | --- |
| 一、环境搭建 | 2026-12-02 ~ 12-14 | 搭建 Windows + Docker 工具链，构建 `xv6-2023:latest`，封装 `xv6.bat`，梳理启动链路与分支策略 | `Dockerfile`、`xv6.bat`、`README.md` |
| 二、五个实验实现 | 2026-12-15 | 按独立分支完成 util、syscall、pgtbl、traps、cow，填写 `answers-*.txt` | 提交 `1d1f1f2`、`15f8f3c`、`63a31bc`、`322166d`、`2409eef` |
| 三、合并与统一评分 | 2026-12-16 | 合并各实验分支，统一 LF 换行，改造 `Makefile` 支持一次 `make grade` 汇总全部实验并修复跨实验输出污染 | 提交 `f43f43b`、`8dc6915` |
| 四、自研扩展 | 2026-12-20 | 先实现静态优先级与 `priotest`，再实现带老化动态优先级与 `agetest` | 提交 `22b49e1`、`e6b5932` |
| 五、文档与比赛提交 | 2026-12-22 ~ 12-25 | 完成课设报告、答辩 PPT、架构图、设计文档与 README，补充 AI 工具声明，按平台要求建 `master` 并设为默认分支、设 Public、推送并归档 | 提交 `c4299ac`、`35390ae`、`d9359ce` |

计划执行中的调整：官方 Docker 镜像下架后改为自建镜像；多实验并行时评分输出互相污染，遂在 `Makefile` 中集中汇总评分；平台明确只归档 `master` 分支，故在初版推至 `util` 后补建 `master` 并同步更新文档说明。

---

## 5. 比赛过程中的重要进展

按提交时间线列出关键里程碑：

| 日期 | 提交 | 进展 |
| --- | --- | --- |
| 12-15 | `1d1f1f2` | util 六个用户程序完成 |
| 12-15 | `15f8f3c`、`c559194` | syscall 的 `trace` / `sysinfo` 与 5 道 GDB 问答完成 |
| 12-15 | `63a31bc` | COW 写时复制 fork 完成（内存方向选做） |
| 12-15 | `322166d` | pgtbl 的 `ugetpid` / `vmprint` / `pgaccess` 完成，`make grade 46/46` |
| 12-15 | `2409eef` | traps 的 `backtrace` / `sigalarm` / `sigreturn` 完成，`make grade 95/95` |
| 12-16 | `f43f43b`、`8dc6915` | 修复 CRLF 评分环境问题；`Makefile` 支持一次 `make grade` 汇总全部实验 |
| 12-16 | `2555a96` ~ `90ce8a0` | syscall、cow、pgtbl、traps 依次合并至主分支 |
| 12-20 | `22b49e1`、`e6b5932` | 静态优先级调度 + `priotest`，带老化动态优先级 + `agetest` |
| 12-25 | `c4299ac`、`35390ae` | 编写 `DESIGN.md`、`README.md` 与 AI 工具使用声明 |
| 12-25 | `d9359ce` | 补齐 `Dockerfile`、建立 `master` 归档分支并更新分支说明 |

阶段性成果：五个实验 `make grade` 实测合计 **391 分**，全部通过；自研扩展 `priotest` / `agetest` 均 PASS；仓库已设为 Public 并具备完整文档与可复现构建环境。

---

## 6. 系统测试情况

### 6.1 测试方式

- **官方评分脚本**：`make grade`（容器内执行 `xv6 grade` 或 `make grade LAB=<lab>`），按 `grade-lab-*` 与 `gradelib.py` 自动启动 QEMU 并逐条匹配输出；改造后的 `Makefile` 支持一次运行汇总全部实验。
- **用户态验证程序**：`pgtbltest`、`alarmtest`、`bttest`、`cowtest`、`trace`、`sysinfotest`，以及自研 `priotest`、`agetest`。
- **手动观察**：`vmprint` 页表打印、GDB 断点与 `answers-*.txt` 问答核对。

### 6.2 测试结果

| 实验 / 程序 | 验证目标 | 结果 |
| --- | --- | --- |
| util | 官方测试用例 | 100 / 100 |
| syscall | trace / sysinfo | 40 / 40 |
| cow | 写时复制正确性 | 110 / 110 |
| pgtbl | 三级页表与访问位检测 | 46 / 46 |
| traps | 报警恢复与栈回溯 | 95 / 95 |
| priotest / agetest | 静态先后与静态/动态差异 | 均 PASS |

五个实验合计 **391 分，全部通过**。典型输出：`pgtbltest: all tests succeeded`；`alarmtest` 的 `test0` ~ `test3` 全部 passed；`bttest` 输出同一内核栈页内的返回地址序列；`priotest: PASS`、`agetest: PASS`。

---

## 7. 遇到的主要问题和解决方法

| 问题 | 现象 | 解决方法 |
| --- | --- | --- |
| 新增系统调用漏注册 | 命令不存在或内核 panic | 五处同步：`user/usys.pl`、`syscall.h`、`syscall.c`、`proc.c`、`sysproc.c`，先在调用表注册再补头文件与用户接口 |
| trapframe 偏移不一致 | 返回用户态后寄存器错乱 | 按 `trampoline.S` 中的偏移常量逐字段核对 `struct trapframe` 布局 |
| COW 引用计数错误 | 页泄漏或重复释放 | fork 时父子各加一次引用，最后一个引用才 `kfree`；缺页路径只改写当前进程页表 |
| 多实验并行评分输出互相污染 | 汇总分数不准 | 修改 `Makefile`，由一次 `make grade` 依次设置 `conf/lab.mk` 并汇总全部实验（提交 `8dc6915`） |
| 多核调度竞态 | 偶发数据竞争 | 先单 CPU 定位逻辑错误，回归基础实验后再验证多核，访问进程列表持锁 |
| 分支切换后残留 `.d` 依赖 | `No rule to make target 'kernel/sysinfo.h'` | 执行 `xv6 clean` 清除旧 `.o` / `.d` 再重新编译 |
| Windows 宿主直接跑 `make` | `make` 不识别 / `exec make failed` | 所有编译评分均在 Docker 容器内执行，宿主通过 `xv6.bat` 调用 |
| Git CRLF 换行 | `/usr/bin/env: 'python3\r': No such file` | 设置 `core.autocrlf false`、`core.eol lf` 并重新检出（提交 `f43f43b`） |
| 官方 Docker 镜像下架 | `repository does not exist` | 本地自建 `xv6-2023:latest`，Dockerfile 随仓库提交 |
| 平台只归档 `master` | 初版推至 `util` 后归档内容不符 | 从 `util` 建立 `master` 并设为默认分支，同步更新 README / DESIGN 说明 |

---

## 8. 分工和协作

### 8.1 模块分工

| 模块 | 负责人 | 主要产出 |
| --- | --- | --- |
| pgtbl、traps | 李金芳 | `ugetpid` / `vmprint` / `pgaccess`、`backtrace` / `sigalarm` / `sigreturn`；`answers-pgtbl.txt`、`answers-traps.txt`；对应实验报告与测试截图 |
| util、syscall、cow | 队员 B（按实际填写） | 六个用户程序、`trace` / `sysinfo`、`answers-syscall.txt`、COW 引用计数与缺页处理 |
| 自研扩展与对比测试 | 队员 C（按实际填写） | 静态 / 带老化动态优先级调度器、`sys_setpriority` / `sys_setschedpolicy`、`priotest.c`、`agetest.c` |
| 汇总、测试与比赛提交 | 全员协作 | `Makefile` 汇总评分、分支合并、答辩 PPT、`DESIGN.md`、`README.md`、GitLab 仓库配置与归档 |

### 8.2 协作方式

- **分支隔离**：开发阶段每个实验独立分支，避免互相覆盖；合并前确认工作区干净。
- **统一回归**：合并后执行 `xv6 clean && xv6 grade`，五个实验统一评分后再进入下一阶段。
- **文档同步**：`README.md` 说明运行与成绩，`DESIGN.md` 记录设计与测试，问答留档于 `answers-*.txt`。
- **AI 工具辅助**：使用 CodeBuddy 辅助环境排障、代码理解、文档整理与仓库提交，所有输出均经本队审阅、修改与实测验证；详见附录。

---

## 9. 提交仓库目录和文件描述

仓库地址：`https://gitlab.eduxiji.net/T2026116609914303/project3328599-430738`（Public，项目 ID `49587`，默认分支 `master`）。

| 路径 | 说明 |
| --- | --- |
| `kernel/` | 内核源码：`vm.c`（Sv39 页表、`vmprint`）、`proc.c`（进程与共享页、调度）、`trap.c` / `printf.c`（陷阱与 `backtrace`）、`syscall.c` / `sysproc.c`（系统调用）、`kalloc.c`（COW 引用计数）等 |
| `user/` | 用户程序与测试：`pgtbltest.c`、`alarmtest.c`、`bttest.c`、`cowtest.c`、`priotest.c`、`agetest.c`、`usys.pl`、`user.ld` 等 |
| `conf/lab.mk` | 当前 `LAB` 配置，用于单实验评分 |
| `Makefile` | 构建、启动与一次 `make grade` 汇总全部实验的评分入口 |
| `grade-lab-*`、`gradelib.py` | 官方评分脚本与测试框架 |
| `answers-*.txt` | syscall / pgtbl / traps 实验问答与 GDB 分析 |
| `DESIGN.md` | 本设计实现文档（比赛设计赛道大纲） |
| `README.md` | 项目简介、环境、构建运行、实测成绩与文档链接 |
| `Dockerfile` | 容器工具链镜像定义（`xv6-2023:latest`） |
| `LICENSE`、`README` | xv6 原版许可证与说明 |
| `.gdbinit.tmpl-riscv`、`.editorconfig`、`.gitattributes`、`.gitignore` | 调试与代码风格配置 |
| `time.txt` | 实验计时记录 |

**构建与运行**：

```bash
docker build -t xv6-2023:latest .        # 首次构建镜像（或使用 xv6.bat）
make qemu                                # 编译并启动 xv6 至 shell
make grade                               # 一次汇总全部实验评分
make grade LAB=traps                     # 单实验评分
```

---

## 10. 比赛收获

### 10.1 技术收获

通过五个实验和一项扩展，系统理解了用户态/内核态边界、系统调用陷入与返回、Sv39 三级页表查找路径与 PTE 权限位（V/R/W/X/U/A）、共享只读页加速、栈帧回溯、定时器中断与完整用户现场恢复、写时复制与引用计数，以及基于优先级的调度与老化防饥饿策略。工程上掌握了分支隔离、`make clean` 清理残留依赖、LF 换行与容器内评分等实践，也体会到「测试不能只看能否启动，必须以官方 `make grade` 与问答记录为依据」。

### 10.2 代码来源与增量贡献

- **基础版本**：MIT 6.1810 `xv6-labs-2023`，实验框架、评分脚本与测试用例属于非本队来源。
- **本队增量贡献**：五个实验的完整实现；`Makefile` 一次汇总评分与跨实验输出污染修复（提交 `8dc6915`）；自研静态 / 带老化动态优先级调度器及 `setpriority` / `setschedpolicy` 系统调用；`priotest` / `agetest` 验证程序；`answers-*.txt` 问答与 GDB 调试记录；本设计文档与 `README.md`。提交历史按功能迭代组织，可逐条追溯。

### 10.3 后续展望

后续可考虑把 `pgaccess` 扫描上限做成可配置、为报警处理加入更细的优先级与嵌套策略、引入时间片抢占式 MLFQ，并补充自动化回归脚本与压测用例，进一步提升调度器的实时性与公平性。

---

## 附录：AI 工具使用声明

### A.1 工具与模型

- 工具：**CodeBuddy**（IDE 内 AI 编码助手 / 编程智能体，具备文件编辑、终端执行、资料检索能力）。
- 模型：**腾讯混元 Hy**（模型 ID `hy4std`；见 IDE 模型偏好记录 `chat-model-preferences.json`）。
- 使用期间：2026 年 12 月 2 日 — 12 月 25 日。

### A.2 使用场景与 AI 工具成果

1. **实验环境与分支管理**：Docker / QEMU / RISC-V 环境排障、`conf/lab.mk` 实验配置切换、拉取 syscall 并切出 cow 分支、重命名分支、合并 syscall 与 cow 分支到 util；对应会话「拉取 syscall 并新建 cow 分支」「重命名分支并完成 COW 实验」「合并 syscall 和 cow 分支到 util」等。
2. **实验代码理解与实现辅助**：在 `kernel/kalloc.c`（COW 页引用计数）、`Makefile`（一次 `make grade` 汇总全部实验、修复跨实验输出污染）等文件的分析与修改过程中提供结对编程辅助；对应会话「[image] 完成这个实验」「[image] 步骤 1：先解除当前卡顿…」及文件改动台账。
3. **扩展方向调研与设计讨论**：会话「实验拓展任务方向建议」提供候选方向；最终由本队确定并自行设计实现静态 / 带老化动态优先级调度器及 setpriority / setschedpolicy 系统调用。
4. **报告与答辩材料**：按模板完成 xv6 课设报告、整理答辩 PPT 内容（会话「按模板完成 xv6 课设报告」）。
5. **比赛提交与文档**：编写本设计文档、`README.md` 与比赛提交文档，配置 GitLab 远端、推送代码（初版推至 `util`，后按比赛平台归档要求建立 `master` 分支并设为默认分支）、排查凭据与可见性设置、整理提交步骤与评分自评（会话「上传 xv6 代码及比赛提交说明」）；对应提交 `c4299ac` 与本次声明提交。

### A.3 本队独立完成与验证

赛题方案设计、内核代码编写、调试与测试由本队完成：五个实验的 `make grade` 实测合计 391 分，`priotest` / `agetest`、GDB 调试记录与 `answers-*.txt` 问答均为本队在开发环境中实测、撰写；AI 输出均经本队审阅、修改与验证后方才采纳，未直接复制 AI 生成代码作为未经验证的作品。

### A.4 与 AI 工具的交互记录

- CodeBuddy IDE 会话历史共 12 个会话（2026-12-02 至 2026-12-25），其中与本项目直接相关的代表性会话：「[image] 完成这个实验」(12-02)、「重命名分支并完成 COW 实验」(12-15)、「拉取 syscall 并新建 cow 分支」(12-15)、「实验拓展任务方向建议」(12-16)、「合并 syscall 和 cow 分支到 util」(12-16)、「按模板完成 xv6 课设报告」(12-22)、「上传 xv6 代码及比赛提交说明」(12-25)。
- 交互记录保存在 IDE 会话历史与本地会话数据库 `~/.codebuddy/codebuddy.db`：`conversations` 表记录会话标题、时间与轮次，`file_change_ledger` 表记录每次文件改动的前后摘要（含 `kernel/kalloc.c`、`Makefile`、`conf/lab.mk`、`README.md`、`DESIGN.md` 等），可按需导出供组委会核查。
- 本次提交的 commit message 中亦声明 AI 工具使用情况；答辩 PPT 中的 AI 工具单独章节由队伍按本声明内容补充，保持与设计文档、开发文档、commit 记录一致。
