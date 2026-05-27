# MOS MIPS SMP Port Plan

## Goal

This directory is the working copy for the MIPS multi-core port. The original
`../已有的代码` directory is kept unchanged as the baseline reference.

The target is a two-CPU QEMU Malta/MIPS32 kernel that preserves the original
single-core MOS behavior, adds basic SMP-safe kernel services, demonstrates
secondary CPU startup and IPI-style cross-CPU work, and boots a minimal shell.

## Implementation Stages

1. Environment and baseline
   - Install and verify `mips-linux-gnu-gcc`, `qemu-system-mipsel`,
     `qemu-system-mips`, `pdftotext`, and `pdftoppm`.
   - Build the copied baseline with `make clean-and-all lab=5_0`.
   - Run the baseline with the original single-core QEMU flags.

2. Kernel primitives
   - Add MIPS `ll/sc` atomics and a simple spinlock API.
   - Add per-CPU metadata, CPU ID helpers, and CPU-local current env/page-dir
     accessors.
   - Protect serial output, page allocator, env allocation, ASID allocation,
     page-table mutation, and scheduler queue state.

3. Multi-core boot and IPI
   - Keep CPU0 on the original boot path.
   - Add CPU-local stacks and secondary CPU entry plumbing.
   - Implement a mailbox-backed cross-CPU call path for the QEMU/MIPS target
     that can be validated by boot logs.

4. Exceptions, timer, memory, and scheduler
   - Save trapframes on each CPU's own kernel stack.
   - Re-arm CP0 Count/Compare per CPU.
   - Avoid scheduling one env on two CPUs at once.
   - Split local TLB invalidation from SMP broadcast invalidation.

5. Minimal shell
   - Add a small `user/sh.c` using the existing console/file APIs.
   - Support `help`, `echo`, `cat <file>`, `ls`, and `halt`.

## Validation Policy

Every stage must run `make` before moving on. QEMU runs are recorded in
`docs/TEST.md`. A feature is only marked passing when the exact command and
observable output are recorded there.
