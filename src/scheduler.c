/* scheduler.c - Round-robin scheduler with aging
 *
 * Policy (see logs/03_scheduler.log for the full rationale):
 *   - Every ready process has an effective priority = base priority + age.
 *   - The runnable process with the highest effective priority is dispatched;
 *     ties go to the smallest pid, which rotates because the winner's age is
 *     reset on dispatch (round-robin emerges from aging).
 *   - `age` of every waiting (READY or BLOCKED) process grows by one on each
 *     scheduling decision and is reset when that process is dispatched. This
 *     is the classic "aging" anti-starvation bonus item.
 *   - A dispatched process receives `quantum` ticks. Each yield consumes one;
 *     when it reaches zero the scheduler runs.
 *
 * The switch itself is cooperative: a process gives up the CPU explicitly by
 * calling scheduler_yield(). This keeps the switch correct and observable
 * without introducing a timer/IDT subsystem. scheduler_tick() below is where
 * a PIT interrupt handler would hook in for preemptive scheduling.
 */
#include "scheduler.h"
#include "process.h"
#include "serial.h"
#include "string.h"

#define MAX_AGE 64u

static uint32_t quantum = 3u;          /* configurable time slice (ticks) */

/* ------------------------------------------------------------------------ */
/* Candidate selection                                                       */
/* ------------------------------------------------------------------------ */

static bool_t is_runnable(pcb_t *p) {
    return p && p->in_use &&
           (p->state == PROC_READY || p->state == PROC_CURRENT);
}

static int32_t effective_priority(pcb_t *p) {
    return (int32_t)p->priority + (int32_t)p->age;
}

/* Choose the runnable process with the highest effective priority. Ties go
 * to the smallest pid; because the winner's age is reset on dispatch while
 * everyone else's keeps growing, the tie-break rotates round-robin by itself.
 * `last_pid` is no longer needed. */
static pid_t pick_next(void) {
    pcb_t *best = process_get(0);       /* idle (pid 0) is a normal candidate */

    if (!is_runnable(best)) {
        best = NULL;
    }
    for (uint32_t i = 0; i < MAX_PROCESSES; i++) {
        pcb_t *p = process_at(i);
        if (!is_runnable(p)) {
            continue;
        }
        if (!best || effective_priority(p) > effective_priority(best) ||
            (effective_priority(p) == effective_priority(best) &&
             p->pid < best->pid)) {
            best = p;
        }
    }
    return best ? best->pid : -1;
}

/* ------------------------------------------------------------------------ */
/* Core scheduling pass                                                     */
/* ------------------------------------------------------------------------ */

static void schedule(void) {
    pcb_t *cur = process_get_current();
    pcb_t *next;
    pid_t next_pid;

    /* Aging: each waiting process gets closer to being dispatched. */
    pcb_t *idle = process_get(0);
    if (idle && idle->state == PROC_READY && idle->age < MAX_AGE) {
        idle->age++;
    }
    for (uint32_t i = 0; i < MAX_PROCESSES; i++) {
        pcb_t *p = process_at(i);
        if (p &&
            (p->state == PROC_READY || p->state == PROC_BLOCKED) &&
            p->age < MAX_AGE) {
            p->age++;
        }
    }

    next_pid = pick_next();
    next = process_get(next_pid);
    if (!next) {
        next = process_get(0);          /* idle is always a safe fallback */
    }
    if (next == cur) {
        if (cur) {
            cur->quantum_left = quantum;
        }
        return;
    }

    /* Only a still-CURRENT process goes back to READY. A process that terminated itself must stay TERMINATED. */
    if (cur && cur->state == PROC_CURRENT) {
        cur->state = PROC_READY;
    }
    next->state = PROC_CURRENT;
    next->quantum_left = quantum;
    next->age = 0;                      /* it has been served: restart aging */
    process_set_current(next);

    /* The call returns in the NEW context. Anything after it (reaping) is therefore safe with respect to the outgoing stack. */
    context_switch(&cur->esp, next->esp);
    process_reap();
}

/* ------------------------------------------------------------------------ */
/* Public API                                                               */
/* ------------------------------------------------------------------------ */

void scheduler_init(void) {
    process_init();
    quantum = 3u;
}

void scheduler_start(void) {
    pcb_t *idle = process_get(0);
    idle->state = PROC_CURRENT;
    /* Switches to the first ready process. Returns only if/when the idle context is dispatched again, so kmain continues its shell loop. */
    schedule();
}

void scheduler_yield(void) {
    pcb_t *cur = process_get_current();

    if (cur && cur->pid > 0 && cur->state == PROC_CURRENT &&
        cur->quantum_left > 0) {
        cur->quantum_left--;
        if (cur->quantum_left > 0) {
            return;                     /* finish the current time slice */
        }
    }
    schedule();                         /* idle or expired slice: switch now */
}

void scheduler_set_quantum(uint32_t ticks) {
    quantum = ticks ? ticks : 1u;
}

uint32_t scheduler_get_quantum(void) {
    return quantum;
}

void scheduler_dump(void) {
    char num[16];
    serial_puts(" policy    : priority + aging, lowest-pid tie\n");
    serial_puts(" quantum   : ");
    serial_puts(itoa(quantum, num, 10));
    serial_puts(" ticks\n");
    serial_puts(" current   : ");
    serial_puts(process_get_current() ? process_get_current()->name : "none");
    serial_puts("\n ready     : ");
    serial_puts(itoa(process_count_state(PROC_READY), num, 10));
    serial_puts("\n blocked   : ");
    serial_puts(itoa(process_count_state(PROC_BLOCKED), num, 10));
    serial_puts("\n active    : ");
    serial_puts(itoa(process_count_active(), num, 10));
    serial_puts("\n");
}
