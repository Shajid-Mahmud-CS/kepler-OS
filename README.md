# kacchiOS - OS Lab Project

A 32-bit baremetal teaching OS extended with a memory manager, a process
manager and a scheduler. The provided starter (boot + serial driver + null
process) is kept intact; the new subsystems live in their own source files.

## Project structure

```
kacchiOS/
├── src/                 sources and build system (submission `src/`)
│   ├── boot.S           multiboot header, BSS clear, entry point  [starter]
│   ├── context_switch.S low-level i386 context switch            [new]
│   ├── kernel.c         boot flow, demo workers, idle shell      [extended]
│   ├── memory.c/.h      heap allocator + stack pool              [new]
│   ├── process.c/.h     PCB table, states, termination, IPC       [new]
│   ├── scheduler.c/.h   priority + aging policy, quantum         [new]
│   ├── serial.c/.h      COM1 driver                              [starter]
│   ├── string.c/.h      freestanding string/memory helpers       [extended]
│   ├── types.h          integer types, bool_t, MAX_PROCESSES     [extended]
│   ├── io.h             port I/O                                 [starter]
│   ├── link.ld          linker script (kernel loaded at 1 MiB)   [starter]
│   └── Makefile         builds kernel.elf; make run / clean      [extended]
├── docs/                Checklist, Project Report, Contribution (LaTeX -> PDF)
├── video/               Demo_Video.mp4 goes here (see video/README.md)
├── logs/                development logs - one per component
├── make_submission.sh   creates the required team-named submission ZIP
└── README.md            this file
```

## Build and run

```bash
cd src
make clean
make
make run          # needs qemu-system-i386; serial output on stdio
```

Toolchain: `gcc -m32`, `as --32`, `ld -m elf_i386`. No libc is used.

## Rebuilding the documents

The three PDFs in `docs/` are typeset from the `.tex` sources next to them.

```bash
cd docs
./build_pdfs.sh   # needs tectonic: sudo pacman -S tectonic
```

## What was implemented

| Component | Key ideas |
| --- | --- |
| Memory manager | one free list over 1 MiB; 8-byte header on every block, best fit + split + two-sided coalesce; 4 KiB stacks carved from the top of the block |
| Process manager | 8-slot PCB table, fabricates an initial switch frame, two-phase termination (mark then reap after switching away), BLOCKED state, bounded IPC mailboxes |
| Scheduler | effective priority = base + aging, lowest-pid tie with rotation from aging, configurable quantum, 16-instruction assembly context switch |

The scheduler is cooperative: processes call `scheduler_yield()`, which is also
the hook where a future PIT interrupt would call `schedule()` for preemptive
multitasking. The starter OS has no IDT/PIC/PIT.

## Shell commands (after boot)

```
help                   list commands
ps                     process table (pid, name, state, priority, age, quantum)
mem                    heap statistics and stack frame size
sched                  policy, quantum and queue counts
create <name>          spawn a worker process
kill <pid>             terminate a process (memory reaped on the next switch)
block / unblock <pid>  BLOCKED state transition
quantum <ticks>        set the time quantum
msg <pid> <text>       send an IPC message
yield                  force a context switch
clear                  scroll the serial console
```

A typical demo starts with three workers - `alpha` and `gamma` at priority 1,
`beta` at priority 2. Their `[name#n] running` lines interleave in slices;
watch the AGE column in `ps` to see aging let the lower-priority workers catch
up.

## Development logs

The `logs/` directory records the reasoning behind each part:

- `logs/00_project_setup.log` - brief analysis, folder layout, toolchain
- `logs/01_memory_manager.log` - allocator and stack decisions
- `logs/02_process_manager.log` - PCB, states, two-phase termination, IPC
- `logs/03_scheduler.log` - policy, quantum, aging, context-switch mechanics
- `logs/04_integration_kernel_shell.log` - boot flow and demo shell
- `logs/05_build_and_verification.log` - fixes, builds and test results

## Packaging for submission

```bash
./make_submission.sh Series_22_Section_C_Group_XX
```

This produces `Series_22_Section_C_Group_XX_kacchiOS.zip` beside this folder
with the required `src/`, `docs/`, `video/` and `README.md` layout. Fill in your
real team name, replace the placeholders in the three PDFs, and record the demo
video before submitting (see `video/README.md`).

## Academic integrity

The course brief permits AI use for *understanding* only. Use the code and
these logs as study material: make sure you can explain every function and
adapt the implementation yourself before submitting it as your team's work.
