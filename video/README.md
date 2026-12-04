# Demo Video

`Demo_Video.mp4` in this folder is the recorded demo (2:01). It was captured
by booting the kernel in QEMU (`make run` from `src/`) and driving these
commands, in this order:

1. Boot messages and the first interleaved worker output
   (`[alpha#n] running`, `[beta#n] running`, ...).
2. `help` - the available commands.
3. `ps` - the process table, pointing out pid, STATE, PRI and AGE columns.
4. `mem` - heap total/used/free and the stack frame size.
5. `sched` - policy, quantum and queue counts.
6. `create delta`, then `ps` - a new process gets a slot, stack and heap.
7. `quantum 1` - the slice length changes at runtime.
8. `block 1`, `ps`, `unblock 1` - the BLOCKED state transition.
9. `msg 2 hello from idle` - the message appears on pid 2's next turn.
10. `kill 2`, `ps`, `mem` - the process slot, stack and heap are released.

While the `[name#n]` lines interleave, note what the scheduler is doing: each
process has its own stack, yields at a quantum boundary, and the idle shell
returns between slices.
