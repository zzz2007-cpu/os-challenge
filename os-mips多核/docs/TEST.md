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
- CPU1 stays in kernel polling mode and services remote calls; user env
  scheduling still runs on CPU0 in this checkpoint.
- `user/sh.c` is a minimal built-in shell; `ls` lists known rootfs files instead
  of walking arbitrary directories.
