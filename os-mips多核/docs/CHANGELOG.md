# Changelog

## 2026-05-27

- Created `os-mips多核/` by copying `../已有的代码/`.
- Added `docs/PLAN.md`, `docs/TEST.md`, and `docs/CHANGELOG.md`.
- Installed and verified the MIPS cross toolchain, QEMU MIPS system emulator,
  and Poppler PDF tools.
- Added `include/atomic.h`, `kern/atomic.S`, `include/spinlock.h`, and
  `kern/spinlock.c` for MIPS `ll/sc` atomics and spinlocks.
- Added `include/smp.h` and `kern/smp.c` for two-CPU metadata, CP0 EBase-based
  CPU IDs, CPU-local stack helpers, RAM mailbox calls, and the boot/IPI smoke
  test.
- Updated `Makefile` QEMU flags to use `-cpu 24Kc -smp $(NR_CPUS) -m 64
  -nographic -M malta`.
- Updated `init/start.S` so CPU0 follows the original boot path while secondary
  CPUs switch to per-CPU stacks and enter `smp_secondary_main`.
- Added `KSTKSIZE` and changed `SAVE_ALL` to save user trapframes on each CPU's
  own kernel stack. Fixed an intermediate bug where stack selection clobbered
  the saved user `$sp`.
- Wrapped `printk` output and the physical page free list with spinlocks.
- Added `env_cpu_id` and `env_pinned_cpu` to `struct Env`; `env_run` now records
  the CPU running each env and keeps CPU-local current env/page-dir pointers.
- Added a scheduler lock around basic runnable-list selection and skip logic for
  envs already marked as running on another CPU.
- Split `tlb_invalidate_local()` from `tlb_invalidate()` and made
  `tlb_invalidate()` broadcast a mailbox shootdown call to initialized CPUs.
- Added `user/sh.c`, included `sh.x` in lab 5 builds, and changed default lab 5
  init to create `user_sh` first and `fs_serv` second so existing `fsipc`
  semantics remain valid.

Current status: `make clean-and-all lab=5_0` passes. QEMU two-core smoke shows
CPU1 initialization and mailbox IPI output. Minimal shell boots and runs `help`,
`ls`, `cat /motd`, and `echo hi`. CPU1 currently services mailbox calls in
kernel mode; full user-env scheduling on CPU1 remains a later stage.
