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

### SMP scheduler update

- Changed `curenv` and `cur_pgdir` from single global variables to per-CPU
  lvalue macros backed by `struct CpuLocal`.
- Added `thiscpu()`, per-CPU scheduler counters, and `smp_sched_ready`.
- Changed `smp_secondary_main()` so CPU1 waits for env creation, then enters
  `schedule(0)` instead of permanently polling the mailbox.
- Kept RAM mailbox calls as an auxiliary path and still poll them before
  scheduling/while idle.
- Reworked `schedule()` to hold the scheduler lock while selecting and marking
  an env as running on the current CPU. It skips envs already running on another
  CPU and envs pinned to a different CPU.
- Updated `sys_set_env_status()`, `sys_ipc_recv()`, `sys_ipc_try_send()`, and
  `env_free()` so runnable-queue updates and `env_cpu_id` changes happen under
  the scheduler lock.
- Added `user/smptest.c` and included `smptest.x` in lab 5 builds.
- Changed default lab 5 init to pin `user_sh` and `fs_serv` to CPU0, then create
  two unpinned `user_smptest` envs for SMP scheduling verification.

Current status: `make clean-and-all lab=5_0` passes. QEMU two-core smoke shows
CPU1 initialization, mailbox IPI output, CPU1 entering the scheduler, and CPU1
running a user `smptest` env while CPU0 runs a different env. Minimal shell/FS
smoke still passes with `help`, `ls`, `cat /motd`, and `echo hi`. Hardware IPI
and hardware-interrupt TLB shootdown are still not claimed.

### Interrupt, mailbox IPI, and TLB shootdown closure

- Changed `kern/genex.S` interrupt handling to call the C dispatcher
  `do_interrupt(struct Trapframe *tf)`, so non-timer interrupts no longer
  fall through into the timer scheduler path.
- Added `do_interrupt()` in `kern/traps.c`. It polls the mailbox, dispatches
  CP0 timer interrupts when `Cause & Status & STATUS_IM7` is set, logs only the
  first few per-CPU timer interrupts, and rate-limits unknown interrupt logs.
- Extended `struct CpuLocal` in `include/smp.h` with controlled counters for
  timer IRQ, mailbox `IPI_CALL`, and TLB shootdown logs.
- Updated `kern/smp.c` so `smp_poll_ipi()` logs the first mailbox/polling
  `IPI_CALL` executions. This is intentionally documented as non-hardware IPI.
- Updated `kern/tlbex.c` so `tlb_invalidate()` logs local broadcast attempts
  and the remote `tlb_shootdown()` handler logs local flush execution through
  the mailbox/polling path.
- Adjusted `user/smptest.c` to keep the SMP test envs alive long enough for
  CPU1 timer interrupt verification without adding a new userland test system.
- Added a global `pmap_lock` in `kern/pmap.c` and split no-lock helpers for
  `pgdir_walk`, `page_lookup`, `page_remove`, and `page_decref`. Public page
  mapping operations now protect page-table creation, PTE changes, and `pp_ref`
  updates with the lock. The intended lock order is `pmap_lock` before
  `page_free_lock`.
- Added `docs/IMPLEMENTATION.md` to record the current SMP model, per-CPU
  state, trap stacks, locks, scheduler constraints, FS/shell CPU0 pinning,
  IPI/TLB shootdown mechanism, verified tests, and known limitations.
- Updated `docs/TEST.md` with the hardware IPI audit, phase logs, timeout log
  paths, final acceptance run, and explicit non-claims.

Verification:

- `make clean-and-all lab=5_0` passed after the timer interrupt changes.
- `/tmp/osmips-smp-timer.log` passed with CPU0 and CPU1 both showing
  `timer irq count` logs and the shell/FS smoke still working.
- `make clean-and-all lab=5_0` passed after the mailbox IPI/TLB logging
  changes.
- `/tmp/osmips-smp-ipi-tlb.log` passed with `mailbox/polling IPI_CALL` and
  `tlb shootdown via mailbox/polling` logs.
- `make clean-and-all lab=5_0` passed after the `pmap_lock` changes.
- `/tmp/osmips-smp-pmap-lock.log` passed with no panic or deadlock observed.
- Final `make clean-and-all lab=5_0` passed.
- `/tmp/osmips-smp-final-irq-ipi-tlb.log` passed the stage acceptance smoke:
  two CPUs booted, CPU1 entered the scheduler, CPU0/CPU1 ran different envs,
  both CPUs logged timer interrupts, mailbox/polling IPI and TLB shootdown ran,
  and shell/FS smoke commands succeeded.

Known limitation retained: no trusted Malta/24Kc hardware IPI MMIO register or
interrupt-line path was confirmed from the local repository, `../任务要求.md`,
`../guide-book.pdf`, QEMU machine help, or local QEMU MIPS docs. This stage
keeps the RAM mailbox/polling path and does not claim hardware interrupt style
IPI.

Follow-up QEMU source audit: cloned the official QEMU GitLab repository,
checked out tag `v8.2.2` to match the local Debian QEMU version, and inspected
`hw/mips/malta.c`, `hw/mips/cps.c`, `hw/intc/mips_gic.c`,
`include/hw/intc/mips_gic.h`, `include/hw/misc/mips_cmgcr.h`,
`target/mips/cpu.c`, and `target/mips/cpu-defs.c.inc`. The audit confirmed
that QEMU Malta only instantiates CPS/GIC when the selected CPU model advertises
`CP0C3_CMGCR`; QEMU's 24Kc/24Kf definitions do not, so the current
`-cpu 24Kc -smp 2` path cannot use the MIPS GIC `WEDGE` mechanism as hardware
IPI. The finding is documented in `docs/TEST.md` and
`docs/IMPLEMENTATION.md`.
