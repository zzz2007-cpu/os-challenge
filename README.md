# MOS MIPS 多核移植项目

本仓库用于完成 MIPS 多核移植挑战：在 QEMU Malta 平台上，将原本面向单核环境的 MOS 内核扩展为可在两核 MIPS 环境下启动、调度并运行最小 shell 的版本。

## 目录说明

```text
.
├── 任务要求.md        # 根据课程任务整理的需求、背景和验收点
├── guide-book.pdf     # MOS 课程参考手册
├── 已有的代码/        # 原始单核 MOS 代码，作为基线保留
└── os-mips多核/       # 多核移植工作目录，当前实现与验证都在这里
```

后续构建、运行和验收请进入 `os-mips多核/` 目录执行。`已有的代码/` 作为原始参考版本保留，不作为本次多核实现的运行入口。

## 实现目标

当前版本面向 `QEMU Malta + MIPS 24Kc + 2 CPU` 的验证环境，实现并验证了以下能力：

- CPU0 按原始 MOS 路径启动，CPU1 进入独立的 secondary CPU 启动路径。
- 每个 CPU 使用独立的 CPU 本地状态和内核栈，避免共享 `curenv`、`cur_pgdir` 和异常栈。
- 基于 MIPS `ll/sc` 实现原子操作和自旋锁。
- 对控制台输出、物理页空闲链表、页表修改和调度关键路径加入同步保护。
- CPU1 能进入 `schedule(0)`，并与 CPU0 运行不同的用户环境。
- 支持两核上的定时器中断处理与受控日志输出。
- 通过 RAM mailbox/polling 实现 IPI-like 跨核调用，用于启动握手和 TLB shootdown 触发。
- 能启动 FS server 和最小 MOS shell，并通过 `help`、`ls`、`cat /motd`、`echo hi` 烟测。

## 环境依赖

需要安装 MIPS 交叉编译工具链和 QEMU MIPS 模拟器：

```sh
sudo apt-get update
sudo apt-get install -y \
  gcc-mips-linux-gnu binutils-mips-linux-gnu gdb-multiarch \
  qemu-system-mips
```

如果需要从 PDF 提取参考资料，可额外安装：

```sh
sudo apt-get install -y poppler-utils
```

本项目当前验证使用的关键工具和参数：

- 交叉编译前缀：`mips-linux-gnu-`
- QEMU：`qemu-system-mipsel`
- CPU：`24Kc`
- CPU 数量：`2`
- 机器：`malta`
- 内存：`64M`

## 构建与运行

进入多核实现目录：

```sh
cd os-mips多核
```

清理并完整构建 Lab 5 目标：

```sh
make clean-and-all lab=5_0
```

运行 QEMU：

```sh
make run lab=5_0
```

`Makefile` 默认使用如下 QEMU 参数：

```text
qemu-system-mipsel -cpu 24Kc -smp 2 -m 64 -nographic -M malta
```

可以使用下面的命令进行 shell 和文件系统烟测：

```sh
printf 'help\rls\rcat /motd\recho hi\r' | timeout 25s make run lab=5_0
```

该命令通常以 `124` 退出，这是预期行为：QEMU 在 shell 提示符处仍保持运行，`timeout` 到时后结束进程。

## 关键实现点

### 多核启动

`init/start.S` 区分启动 CPU 和 secondary CPU。CPU0 继续执行原始初始化流程，CPU1 切换到自己的内核栈后进入 `smp_secondary_main()`，等待 CPU0 创建初始用户环境，再进入调度器。

### CPU 本地状态

`include/smp.h` 和 `kern/smp.c` 定义了 `struct CpuLocal`，用于保存 CPU ID、当前环境、当前页目录、调度状态和调试计数。`curenv` 与 `cur_pgdir` 已改为 CPU-local 语义，避免两个 CPU 覆盖同一个全局状态。

### 同步与锁

`kern/atomic.S` 提供基于 MIPS `ll/sc` 的原子操作，`include/spinlock.h` 和 `kern/spinlock.c` 在此基础上实现自旋锁。当前锁覆盖了 console 输出、物理页分配、页表更新和调度选择等共享路径。

### 调度与环境归属

`struct Env` 增加 `env_cpu_id` 和 `env_pinned_cpu`。调度器在锁内选择 runnable env，并跳过已经在其他 CPU 上运行的 env。FS server 和 shell 固定在 CPU0，两个 `smptest` 用户环境不固定 CPU，用于验证 CPU0/CPU1 可以并行运行不同 env。

### 中断与 TLB shootdown

异常入口使用每 CPU 独立内核栈保存 trapframe。`do_interrupt()` 负责分发中断并处理 CP0 timer interrupt。TLB invalidate 逻辑拆分为本地 invalidate 和跨核 broadcast；跨核部分通过 mailbox/polling call path 触发目标 CPU 执行本地 flush。

## 已验证结果

当前文档记录的最终验收烟测包括：

```sh
make clean-and-all lab=5_0
printf 'help\rls\rcat /motd\recho hi\r' | timeout 25s make run lab=5_0
```

已确认现象：

- CPU0 和 CPU1 均能在 `-M malta -cpu 24Kc -smp 2` 下启动。
- CPU1 不再停留在启动等待循环，而是进入 `schedule(0)`。
- CPU0 与 CPU1 能运行不同的用户 env。
- CPU0 和 CPU1 都能打印 timer interrupt 日志。
- mailbox/polling `IPI_CALL` 可触发目标 CPU 执行跨核调用。
- TLB shootdown 可通过 mailbox/polling 路径触发远端 CPU 执行本地 flush。
- FS server 和最小 shell 可正常工作，`help`、`ls`、`cat /motd`、`echo hi` 烟测通过。

详细验证命令、日志片段和阶段记录见：

- `os-mips多核/docs/TEST.md`
- `os-mips多核/docs/IMPLEMENTATION.md`
- `os-mips多核/docs/CHANGELOG.md`

## 当前限制

当前版本不声称完成以下内容：

- 没有实现硬件中断式 IPI。
- 没有实现硬件中断式 TLB shootdown。
- mailbox/polling IPI-like 路径依赖目标 CPU 在内核控制点轮询 mailbox。
- 仅支持并验证了 2 个 CPU。
- FS server 和 shell 仍固定在 CPU0。
- shell 是 Lab 5 烟测用的最小 shell，不包含完整 Lab 6 的 spawn、pipe、wait 等用户态能力。

关于硬件 IPI：本地仓库、`任务要求.md`、`guide-book.pdf`、QEMU machine help、本地 QEMU MIPS 文档和 QEMU v8.2.2 源码审计均未确认 `Malta + 24Kc` 下可信的硬件 IPI MMIO/中断线。QEMU 的 CPS/GIC `WEDGE` 路径需要 CPU model 支持 `CP0C3_CMGCR`，而当前验证使用的 24Kc/24Kf 路径不会实例化该机制。因此当前实现保留 RAM mailbox/polling 方案，并在日志和文档中明确标注为非硬件 IPI。

## 建议验收方式

1. 进入 `os-mips多核/`。
2. 执行 `make clean-and-all lab=5_0`，确认构建通过。
3. 执行 `printf 'help\rls\rcat /motd\recho hi\r' | timeout 25s make run lab=5_0`。
4. 在输出中检查 CPU0/CPU1 启动、CPU1 进入调度器、两核 timer interrupt、mailbox/polling IPI_CALL、TLB shootdown 和 shell 命令输出。

如果只需要查看实现说明，可以先阅读 `os-mips多核/docs/IMPLEMENTATION.md`；如果需要核对每次验证命令和结果，可以阅读 `os-mips多核/docs/TEST.md`。
