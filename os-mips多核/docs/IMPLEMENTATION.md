# SMP Implementation Notes

## Scope

This tree targets the Lab 5 smoke path on QEMU Malta with `QEMU_CPU=24Kc` and
`NR_CPUS=2`. It does not implement the full Lab 6 userland feature set.

The current SMP work is intentionally conservative: CPU-local state, per-CPU
kernel stacks, scheduler exclusion for shared envs, protected page mapping
updates, per-CPU timer interrupt handling, and a RAM mailbox/polling call path
for IPI-like work.

## SMP model

CPU0 follows the original kernel boot path. Secondary CPUs enter a separate
startup path in `init/start.S`, switch to their own kernel stack, initialize
CPU-local state in `smp_secondary_main()`, and wait until CPU0 has created the
initial envs. CPU1 then enters `schedule(0)`.

The supported CPU count is two. The Makefile runs QEMU with Malta, 24Kc, and
`-smp 2`.

## Per-CPU data

`struct CpuLocal` stores the CPU id, current env pointer, current page
directory pointer, scheduler state, and controlled debug counters. `curenv` and
`cur_pgdir` are CPU-local lvalues backed by this structure, so CPU0 and CPU1 do
not overwrite each other's active env pointer while scheduling.

CPU identity is derived from CP0 EBase CPU numbering. This is sufficient for the
current QEMU Malta/24Kc two-core configuration used by the tests.

## Per-CPU stacks and Trapframes

Each CPU has its own kernel stack. Secondary CPU startup selects the CPU-local
stack before calling C code. Exception entry also selects a per-CPU kernel stack
before saving the trapframe, so CPU0 and CPU1 do not save traps on the same
kernel stack.

`SAVE_ALL` preserves the interrupted user stack pointer while calculating the
CPU-local kernel stack offset. A previous intermediate bug clobbered that value;
the current implementation keeps the saved user `$sp` intact.

## Atomic operations and spinlocks

MIPS `ll/sc` atomics are implemented in `kern/atomic.S` and wrapped by
`include/atomic.h`. `spinlock_t` is built on those atomics.

Current lock coverage:

- `printk` uses a lock to reduce concurrent console corruption.
- The physical page free list is protected by `page_free_lock`.
- The scheduler runnable selection and env CPU ownership state are protected by
  the scheduler lock.
- Page-table creation, PTE modification, and page reference count updates are
  protected by `pmap_lock`.

The intended memory-management lock order is `pmap_lock` before
`page_free_lock`. Remote TLB handlers do not acquire `pmap_lock`.

## Scheduler and Env ownership

Each env records the CPU currently running it through `env_cpu_id`. The
scheduler marks an env as owned by the selected CPU while holding the scheduler
lock. Other CPUs skip envs already marked as running elsewhere.

`env_pinned_cpu` is used for envs that must remain on a specific CPU. The FS
server and shell are pinned to CPU0 so the existing `fsipc` assumptions remain
valid. Two `smptest` envs are left unpinned for the SMP scheduler smoke test,
which verifies that CPU0 and CPU1 can run different user envs.

## Interrupt and timer handling

`kern/genex.S` dispatches interrupts to `do_interrupt(struct Trapframe *tf)`.
The C dispatcher checks pending CP0 interrupt bits with `Cause & Status`.
Timer interrupts are recognized through `STATUS_IM7`.

The timer handler logs only the first few interrupts per CPU:

```text
[cpu] timer irq count = n env=env_id
```

The scheduler return path still relies on the existing clock reset path during
trapframe restore. The test evidence shows timer interrupts on both CPU0 and
CPU1 while user envs are running.

## IPI implementation

Hardware interrupt style IPI is not implemented in this stage.

The audited local sources and QEMU help did not confirm a trusted Malta/24Kc
hardware IPI MMIO register or interrupt line. `../任务要求.md` leaves the IPI
address macros as platform-dependent placeholders, and `../guide-book.pdf` did
not provide a concrete Malta hardware IPI register path in the local keyword
audit.

A QEMU `v8.2.2` source audit confirms why this is true for the current run:
Malta only creates the CPS/GIC path when `cpu_type_supports_cps_smp()` sees
`CP0C3_CMGCR` in the selected CPU model. QEMU's 24Kc and 24Kf CPU definitions
do not set that bit, so `-cpu 24Kc -smp 2` uses `create_cpu_without_cps()` and
does not expose the MIPS GIC `WEDGE` register path. The GIC route exists in
QEMU for other CPU models such as `P5600`, but using it would change the tested
CPU model and needs a separate bring-up.

No synthetic `IPI_SET` or `IPI_CLEAR` register was added.

Current IPI-like behavior uses a RAM mailbox:

1. The sender writes the target CPU mailbox with `IPI_CALL`.
2. The sender stores the function and two arguments in shared call slots.
3. The target CPU polls the mailbox at controlled kernel points.
4. `smp_poll_ipi()` executes the remote function and clears the mailbox.

Logs are intentionally labeled `mailbox/polling IPI_CALL` to avoid claiming a
hardware interrupt path.

## TLB shootdown

`tlb_invalidate_local(asid, va)` performs the local TLB invalidation.
`tlb_invalidate(asid, va)` performs the local invalidation first, then broadcasts
`tlb_shootdown(asid, va)` to initialized peer CPUs through the mailbox/polling
call path.

This is conservative and verified by logs, but it is not hardware interrupt
driven. The remote CPU runs the local flush when it next polls the mailbox.

## Memory management locking

The physical free list remains protected by `page_free_lock`.

`kern/pmap.c` adds `pmap_lock` around public page mapping operations. Internal
no-lock helpers keep the public lock boundary simple and avoid recursive
deadlocks:

- `pgdir_walk_nolock()`
- `page_lookup_nolock()`
- `page_remove_nolock()`
- `page_decref_nolock()`

The protected operations cover page-table page creation, PTE updates, `pp_ref`
increments, and `pp_ref` decrements. Freeing a page can still enter
`page_free_lock`, so the lock order remains `pmap_lock -> page_free_lock`.

## Verified tests

The following commands passed in this stage:

```sh
make clean-and-all lab=5_0
printf 'help\rls\rcat /motd\recho hi\r' | timeout 20s make run lab=5_0
printf 'help\rls\rcat /motd\recho hi\r' | timeout 25s make run lab=5_0
```

Logs saved during the staged verification:

- `/tmp/osmips-smp-timer.log`
- `/tmp/osmips-smp-ipi-tlb.log`
- `/tmp/osmips-smp-pmap-lock.log`
- `/tmp/osmips-smp-final-irq-ipi-tlb.log`

Verified output includes:

- CPU0 and CPU1 boot.
- CPU1 enters the scheduler.
- CPU0 and CPU1 run different user envs.
- CPU0 and CPU1 both log timer interrupts.
- CPU1 executes mailbox/polling `IPI_CALL` work.
- TLB shootdown is invoked and executed through mailbox/polling.
- FS server and minimal shell smoke still pass.

## Known limitations

- Only two CPUs are supported and tested.
- IPI is RAM mailbox/polling, not a hardware interrupt.
- TLB shootdown uses the mailbox/polling call path and therefore depends on
  target CPU polling latency.
- FS server and shell remain pinned to CPU0.
- The shell is minimal and only covers the Lab 5 smoke commands.
- Full Lab 6 features such as spawn, pipe, and wait are intentionally out of
  scope for this stage.
