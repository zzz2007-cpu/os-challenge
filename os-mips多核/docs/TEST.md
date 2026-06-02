# Test Log

## 2026-05-27 Environment

Initial `command -v` check found the MIPS cross compiler, QEMU MIPS binaries,
and Poppler tools missing from the shell.

Installed with:

```sh
printf '%s\n' '2007313qwe' | sudo -S apt-get update
printf '%s\n' '2007313qwe' | sudo -S apt-get install -y \
  gcc-mips-linux-gnu binutils-mips-linux-gnu gdb-multiarch \
  qemu-system-mips poppler-utils
```

Verified tools:

```text
/usr/bin/mips-linux-gnu-gcc
/usr/bin/qemu-system-mipsel
/usr/bin/qemu-system-mips
/usr/bin/pdftotext
/usr/bin/pdftoppm
```

QEMU `qemu-system-mipsel -cpu help` includes `24Kc`, `24KEc`, and `24Kf`.

## Baseline Build

Command:

```sh
make clean-and-all lab=5_0
```

Result: passed. The original warnings in `kern/env.c` remain:

```text
env.c:173:13: warning: unused variable 'i'
env.c:409:13: warning: variable 'r' set but not used
```

Baseline single-core smoke command before SMP edits:

```sh
timeout 6s make run lab=5_0
```

Observed output reached VM initialization and then timed out in the expected
long-running user workload:

```text
init.c:	mips_init() is called
Memory size: 65536 KiB, number of pages: 16384
pmap.c:	 mips vm init success
```

Unmodified two-core smoke command:

```sh
timeout 6s qemu-system-mipsel -cpu 24Kc -smp 2 -m 64 -nographic -M malta \
  -drive id=ide0,file=target/fs.img,if=ide,format=raw \
  -drive id=ide1,file=target/empty.img,if=ide,format=raw \
  -no-reboot -kernel target/mos
```

Result: failed before SMP changes. Both CPUs entered the original single-core
boot path and one CPU panicked in `passive_alloc` with `BadVA=00000000`.

## QEMU Runs

### SMP boot and mailbox IPI

Command:

```sh
timeout 8s make run lab=5_0
```

Result: passed after replacing the secondary CPU's `wait` loop with polling on
the RAM mailbox. Key output:

```text
[0] boot cpu initialized
[1] secondary cpu initialized
[0] starting secondary cpus
[0] Sending IPI message to slave CPUs
[1] Received IPI message
```

### Shell, filesystem, and two-core smoke

Command:

```sh
printf 'help\rls\rcat /motd\recho hi\r' | timeout 12s make run lab=5_0
```

Result: passed. Timeout exit code `124` is expected because QEMU keeps running
after the shell prompt. Key output:

```text
[0] boot cpu initialized
[1] secondary cpu initialized
[0] Sending IPI message to slave CPUs
[1] Received IPI message
FS is running
MOS shell ready. Type 'help'.
MOS> help
help ls cat echo halt
MOS> ls
/motd
/newmotd
MOS> cat /motd
This is /motd, the message of the day.

Welcome to the MOS kernel, now with a file system!
MOS> echo hi
hi
MOS>
```

During this stage one regression was found and fixed: the per-CPU stack change
in `SAVE_ALL` initially overwrote `k0`, which held the interrupted user stack
pointer. The fix uses `k1` for CPU-stack offset calculation and keeps `k0`
unchanged.

## Current Limits

- Secondary CPU startup and IPI are implemented with a RAM mailbox/polling
  path, not a Malta hardware IPI register.
- `user/sh.c` is a minimal built-in shell; `ls` lists known rootfs files instead
  of walking arbitrary directories.
- TLB shootdown still uses the conservative mailbox call interface. This run
  validates local TLB invalidation and scheduler-visible cross-CPU calls, not a
  hardware interrupt based shootdown.

### SMP scheduler checkpoint

Command:

```sh
make clean-and-all lab=5_0
```

Result: passed. The same two original `kern/env.c` warnings remain.

Command:

```sh
set -o pipefail
printf 'help\rls\rcat /motd\recho hi\r' | \
  timeout 20s make run lab=5_0 | tee /tmp/osmips-smp-sched-final.log
```

Result: passed. Timeout exit code `124` is expected because QEMU keeps running
after the shell prompt. Key output:

```text
[0] boot cpu initialized
[1] secondary cpu initialized
[0] Sending IPI message to slave CPUs
[1] Received IPI message
[1] entering scheduler
[0] env 00002003 first run epc=4000c0 sp=7f3fdff8
[1] env 00001802 first run epc=4000c0 sp=7f3fdff8
[0] env 00001001 first run epc=400ab0 sp=7f3fdff8
FS is running
smptest env 00001802 iter 0
[0] env 00000800 first run epc=400610 sp=7f3fdff8
MOS shell ready. Type 'help'.
smptest env 00002003 iter 0
...
MOS> help
help ls cat echo halt
MOS> ls
/motd
/newmotd
MOS> cat /motd
This is /motd, the message of the day.

Welcome to the MOS kernel, now with a file system!
MOS> echo hi
hi
MOS>
```

This proves CPU1 no longer stays in the secondary mailbox polling loop: it
enters `schedule(0)` and runs user env `00001802`. CPU0 concurrently runs a
different test env and the pinned FS/shell envs. The two `smptest` envs finish
and destroy themselves without a duplicate-running-env panic or scheduler
queue corruption in this run.

## Interrupt, Mailbox IPI, and TLB Shootdown Closure

### Hardware IPI audit

Commands checked:

```sh
qemu-system-mipsel -M help | rg -i "malta|mips"
qemu-system-mipsel -M malta,help
qemu-system-mipsel -cpu help | rg -i "24K|r24"
timeout 3s qemu-system-mipsel -M malta,dumpdtb=/tmp/malta.dtb -nographic -nodefaults
rg -n "IPI|mailbox|MALTA|GIC|CPC|CORE|interrupt" \
  include/malta.h Makefile kern/smp.c include/smp.h \
  /usr/share/doc/qemu-system-common/system/target-mips.html
rg -n "IPI|ipi|中断|时钟|TLB|shootdown|Shootdown" ../任务要求.md
pdftotext ../guide-book.pdf /tmp/osmips-guide-book.txt
rg -n -i "IPI|inter-processor|interrupt|timer|Count|Compare|TLB|shootdown|mailbox|Malta|GIC|CPC" \
  /tmp/osmips-guide-book.txt
```

Observed evidence:

```text
malta                MIPS Malta Core LV (default)
 24Kc
 24KEc
 24Kf
```

`../任务要求.md` describes the desired IPI register macros as placeholders such
as `your_ipi_base_address`, and explicitly says the actual address must be
determined from the QEMU Malta platform and MIPS multicore implementation. It
does not provide a concrete trusted IPI base address.

`../guide-book.pdf`, converted with `pdftotext`, contains the original Malta
QEMU command shape and the single-core TLB invalidation guidance around
`tlb_invalidate()`, but the keyword search did not find a concrete hardware
IPI register path, IPI interrupt line, GIC/CPC IPI programming model, or TLB
shootdown implementation.

`include/malta.h` only defines the existing Malta PCI/FPGA/serial/IDE/halt
addresses used by this tree. `include/smp.h` and `kern/smp.c` only had the RAM
mailbox path. Local QEMU machine help exposed Malta and SMP options, but no
trusted hardware IPI MMIO register or interrupt-line interface. The attempted
`dumpdtb` command timed out and did not create `/tmp/malta.dtb`.

Additional QEMU source audit:

```sh
git clone --depth=1 --filter=blob:none https://gitlab.com/qemu-project/qemu.git /tmp/qemu
cd /tmp/qemu
git fetch --depth=1 origin tag v8.2.2
git checkout v8.2.2
rg -n "cpu_type_supports_cps_smp|24Kc|24Kf|P5600|CP0C3_CMGCR|GIC_BASE_ADDR|GIC_SH_WEDGE_OFS|create_cps|create_cpu_without_cps" \
  hw/mips/malta.c hw/mips/cps.c hw/intc/mips_gic.c \
  include/hw/intc/mips_gic.h include/hw/misc/mips_cmgcr.h \
  target/mips/cpu.c target/mips/cpu-defs.c.inc
```

Observed in QEMU `v8.2.2`, matching local `qemu-system-mipsel --version`:

```text
target/mips/cpu-defs.c.inc:203:        .name = "24Kc",
target/mips/cpu-defs.c.inc:247:        .name = "24Kf",
target/mips/cpu-defs.c.inc:427:        .name = "P5600",
target/mips/cpu-defs.c.inc:437:                       (1 << CP0C3_CMGCR) | ...
target/mips/cpu.c:664:bool cpu_type_supports_cps_smp(const char *cpu_type)
target/mips/cpu.c:667:    return (mcc->cpu_def->CP0_Config3 & (1 << CP0C3_CMGCR)) != 0;
include/hw/intc/mips_gic.h:24:#define GIC_BASE_ADDR           0x1bdc0000ULL
include/hw/intc/mips_gic.h:55:#define GIC_SH_WEDGE_OFS            0x0280
hw/intc/mips_gic.c:298:    case GIC_SH_WEDGE_OFS:
hw/mips/malta.c:1072:    if ((ms->smp.cpus > 1) && cpu_type_supports_cps_smp(ms->cpu_type)) {
hw/mips/malta.c:1073:        create_cps(ms, s, cbus_irq, i8259_irq);
hw/mips/malta.c:1075:        create_cpu_without_cps(ms, s, cbus_irq, i8259_irq);
```

The 24Kc and 24Kf CPU definitions do not set `CP0C3_CMGCR`, so QEMU Malta does
not instantiate the CPS/GIC path for the current `-cpu 24Kc -smp 2` run. The
QEMU GIC path has a possible global interrupt `WEDGE` mechanism, but it is only
available when Malta uses CPS/GIC, for example with CPU models that advertise
`CP0C3_CMGCR` such as `P5600`. Switching to that route would change the CPU
model away from the current R24K/24Kc assumption and would require a separate
bring-up and validation pass.

Conclusion: this stage does not implement or claim a hardware interrupt style
IPI. Current IPI and remote TLB shootdown triggering remain RAM
mailbox/polling, with logs explicitly labeled `mailbox/polling`.

### Phase A: per-CPU timer interrupt

Build command:

```sh
make clean-and-all lab=5_0
```

Result: passed. The same two old `kern/env.c` warnings remain.

QEMU command:

```sh
set -o pipefail
printf 'help\rls\rcat /motd\recho hi\r' | \
  timeout 20s make run lab=5_0 2>&1 | tee /tmp/osmips-smp-timer.log
```

Result: passed. Exit code `124` is expected because the shell remains live
after the smoke commands. Key output:

```text
[0] boot cpu initialized
[1] secondary cpu initialized
[1] entering scheduler
[0] env 00002003 first run epc=4000d0 sp=7f3fdff8
[1] env 00001802 first run epc=4000d0 sp=7f3fdff8
[1] timer irq count = 1 env=00001802
[0] timer irq count = 1 env=00002003
FS is running
MOS shell ready. Type 'help'.
help ls cat echo halt
/motd
/newmotd
This is /motd, the message of the day.
Welcome to the MOS kernel, now with a file system!
MOS> echo hi
hi
```

This validates that both CPU0 and CPU1 initialize enough timer state to take a
timer interrupt and return through the scheduler path. CPU1's log appears while
it is running user env `00001802`, not only during the first handoff into
`schedule(0)`.

### Phase B/C: mailbox IPI_CALL and TLB shootdown

Build command:

```sh
make clean-and-all lab=5_0
```

Result: passed.

QEMU command:

```sh
set -o pipefail
printf 'help\rls\rcat /motd\recho hi\r' | \
  timeout 20s make run lab=5_0 2>&1 | tee /tmp/osmips-smp-ipi-tlb.log
```

Result: passed. Exit code `124` is expected. Key output:

```text
[1] mailbox/polling IPI_CALL count = 1
[1] Received IPI message
[1] tlb shootdown via mailbox/polling count=1 asid=0 va=00400000
[0] tlb invalidate broadcast via mailbox/polling count=1 asid=0 va=00400000
[1] timer irq count = 1 env=00001802
[0] timer irq count = 1 env=00002003
MOS shell ready. Type 'help'.
help ls cat echo halt
hi
```

This validates the current conservative shootdown interface: the initiating CPU
does a local TLB invalidate, then writes a mailbox `IPI_CALL`; CPU1 polls the
mailbox, enters the remote call path, and runs `tlb_shootdown()` locally. This
is not hardware interrupt driven IPI.

### Phase D: pmap lock smoke

Build command:

```sh
make clean-and-all lab=5_0
```

Result: passed.

QEMU command:

```sh
set -o pipefail
printf 'help\rls\rcat /motd\recho hi\r' | \
  timeout 20s make run lab=5_0 2>&1 | tee /tmp/osmips-smp-pmap-lock.log
```

Result: passed. Exit code `124` is expected. No panic or deadlock was observed.
The log still includes CPU0/CPU1 timer interrupts, mailbox/polling IPI calls,
TLB shootdown logs, and the shell/FS smoke commands.

### Final acceptance run

Build command:

```sh
make clean-and-all lab=5_0
```

Result: passed.

QEMU command:

```sh
set -o pipefail
printf 'help\rls\rcat /motd\recho hi\r' | \
  timeout 25s make run lab=5_0 2>&1 | tee /tmp/osmips-smp-final-irq-ipi-tlb.log
```

Result: passed. Exit code `124` is expected because QEMU is still waiting at
the shell prompt. Some console lines are interleaved by concurrent CPU printk,
but the required events are present:

```text
[0] boot cpu initialized
[1] secondary cpu initialized
[0] starting secondary cpus
[1] mailbox/polling IPI_CALL count = 1
[1] Received IPI message
[1] tlb shootdown via mailbox/polling count=1 asid=0 va=00400000
[1] entering scheduler
[0] env 00002003 first run epc=4000d0 sp=7f3fdff8
[1] env 00001802 first run epc=4000d0 sp=7f3fdff8
[0] timer irq count = 1 env=00002003
[1] timer irq count = 1 env=00001802
[0] env 00001001 first run epc=400ab0 sp=7f3fdff8
FS is running
[0] env 00000800 first run epc=400610 sp=7f3fdff8
MOS shell ready. Type 'help'.
help ls cat echo halt
/motd
/newmotd
This is /motd, the message of the day.
Welcome to the MOS kernel, now with a file system!
MOS> echo hi
hi
```

Accepted for this stage:

- CPU0 and CPU1 boot under `-M malta -cpu 24Kc -smp 2`.
- CPU1 enters `schedule(0)`.
- CPU0 and CPU1 run different user envs.
- CPU0 and CPU1 both show controlled timer interrupt logs.
- `IPI_CALL` and TLB shootdown are verified through RAM mailbox/polling.
- Minimal shell/FS smoke still passes.

Not accepted or claimed:

- Hardware interrupt style IPI is not implemented.
- Hardware interrupt style TLB shootdown is not implemented.
- Lab6 spawn/pipe/wait is not implemented in this stage.
