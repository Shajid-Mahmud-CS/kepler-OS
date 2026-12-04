/* process.c - Process creation, states, termination and IPC
 *
 * See logs/02_process_manager.log for the design rationale.
 *
 * Context-switch note: a brand new process does not have a saved context yet.
 * We fabricate one on top of its stack:
 *
 *      high addresses
 *        [ return address = process_trampoline ]
 *        [ saved ebp = 0 ]
 *        [ saved ebx = 0 ]
 *        [ saved esi = 0 ]
 *        [ saved edi = 0 ]   <- pcb->esp points here
 *      low addresses
 *
 * context_switch() pops EDI, ESI, EBX, EBP and then RETs into the trampoline.
 *
 * context_switch() pops the four registers and `ret`s into the trampoline,
 * which calls the process entry function and terminates it on return.
 */
#include "process.h"
#include "memory.h"
#include "scheduler.h"
#include "serial.h"
#include "string.h"

static pcb_t  process_table[MAX_PROCESSES];
static pcb_t  idle_pcb;                 /* pid 0, uses the boot stack */
static pid_t  next_pid = 1;
static pcb_t *current = &idle_pcb;

static void process_trampoline(void);   /* forward declaration (defined below) */

/* ------------------------------------------------------------------------ */
/* Initialisation                                                            */
/* ------------------------------------------------------------------------ */

void process_init(void) {
    memset(process_table, 0, sizeof(process_table));
    memset(&idle_pcb, 0, sizeof(idle_pcb));

    idle_pcb.in_use = 1;
    idle_pcb.pid = 0;
    strncpy(idle_pcb.name, "null", PROC_NAME_LEN);
    idle_pcb.state = PROC_CURRENT;
    idle_pcb.priority = 1;
    idle_pcb.age = 0;
    idle_pcb.stack_top = NULL;          /* it runs on boot.S's stack */
    idle_pcb.heap = NULL;

    next_pid = 1;
    current = &idle_pcb;
}

/* ------------------------------------------------------------------------ */
/* Creation                                                                  */
/* ------------------------------------------------------------------------ */

pid_t process_create(const char *name, void (*entry)(void), uint32_t priority) {
    pcb_t *p = NULL;
    uint32_t *sp;
    void *heap;

    for (uint32_t i = 0; i < MAX_PROCESSES; i++) {
        if (!process_table[i].in_use) {
            p = &process_table[i];
            break;
        }
    }
    if (!p || !entry || !name) {
        return -1;                       /* table full or bad argument */
    }

    sp = stack_alloc();
    if (!sp) {
        return -1;                       /* no free stack frame */
    }
    heap = kmalloc(PROC_HEAP_SIZE);
    if (!heap) {
        stack_free(sp);                  /* roll back the stack reservation */
        return -1;
    }

    memset(p, 0, sizeof(*p));
    p->in_use = 1;
    p->pid = next_pid++;
    strncpy(p->name, name, PROC_NAME_LEN - 1);
    p->entry = entry;
    p->state = PROC_READY;
    p->stack_top = sp;
    p->heap = heap;
    p->priority = priority ? priority : 1;
    if (p->priority > 7) {
        p->priority = 7;
    }
    p->age = 0;
    p->quantum_left = 0;                 /* scheduler fills this on dispatch */
    p->exit_code = 0;
    p->reap_pending = 0;

    /* Fabricate the initial context consumed by context_switch().
       The stack grows DOWN, and context_switch() restores in this order:
           pop edi -> pop esi -> pop ebx -> pop ebp -> ret
       so the lowest address must hold edi and the highest the ret target. */
    *--sp = (uint32_t)process_trampoline;/* ret target (highest address) */
    *--sp = 0;                           /* ebp */
    *--sp = 0;                           /* ebx */
    *--sp = 0;                           /* esi */
    *--sp = 0;                           /* edi (lowest, becomes saved ESP) */
    p->esp = (uint32_t)sp;
    p->ebp = 0;

    return p->pid;
}

/* Entry stub used as the initial return address of every new process. */
static void process_trampoline(void) {
    pcb_t *self = process_get_current();

    if (self && self->entry) {
        self->entry();                   /* run the real process body */
    }
    self = process_get_current();
    if (self && self->pid > 0) {
        process_terminate(self->pid);
    }
    /* A terminated process must leave its stack before it can be reaped.
       Yielding forces that context switch; the loop is only a safety net. */
    for (;;) {
        scheduler_yield();
    }
}

/* ------------------------------------------------------------------------ */
/* Termination and reaping                                                   */
/* ------------------------------------------------------------------------ */

int process_terminate(pid_t pid) {
    pcb_t *p;

    if (pid == 0) {
        return -1;                       /* idle must never be terminated */
    }
    p = process_get(pid);
    if (!p || !p->in_use || p->state == PROC_TERMINATED) {
        return -1;
    }
    p->state = PROC_TERMINATED;
    p->exit_code = 0;
    p->reap_pending = 1;
    return 0;
}

/* Called by the scheduler AFTER switching away from a terminated context, so
   freeing its stack can never pull the rug out from under running code. */
void process_reap(void) {
    for (uint32_t i = 0; i < MAX_PROCESSES; i++) {
        pcb_t *p = &process_table[i];
        if (!p->in_use || p->state != PROC_TERMINATED || !p->reap_pending) {
            continue;
        }
        if (p->heap) {
            kfree(p->heap);
        }
        if (p->stack_top) {
            stack_free(p->stack_top);
        }
        memset(p, 0, sizeof(*p));        /* release the table slot */
    }
}

/* ------------------------------------------------------------------------ */
/* State transitions                                                         */
/* ------------------------------------------------------------------------ */

int process_set_state(pid_t pid, proc_state_t state) {
    pcb_t *p;
    if (pid == 0) {
        return -1;                       /* idle state is managed internally */
    }
    p = process_get(pid);
    if (!p || !p->in_use || p->state == PROC_TERMINATED) {
        return -1;
    }
    p->state = state;
    return 0;
}

int process_block(pid_t pid) {
    if (current && current->pid == pid) {
        return -1;                       /* a running process cannot block itself */
    }
    return process_set_state(pid, PROC_BLOCKED);
}

int process_unblock(pid_t pid) {
    pcb_t *p = process_get(pid);
    if (!p || p->state != PROC_BLOCKED) {
        return -1;
    }
    p->state = PROC_READY;
    p->age = 0;                          /* it waited long enough already */
    return 0;
}

/* ------------------------------------------------------------------------ */
/* Queries and utilities                                                     */
/* ------------------------------------------------------------------------ */

pcb_t *process_get(pid_t pid) {
    if (pid == 0) {
        return &idle_pcb;
    }
    for (uint32_t i = 0; i < MAX_PROCESSES; i++) {
        if (process_table[i].in_use && process_table[i].pid == pid) {
            return &process_table[i];
        }
    }
    return NULL;
}

/* Return the PCB in table slot `slot`, or NULL if the slot is empty.
 * The scheduler walks slots (not pids) so it keeps working after pids
 * have grown past MAX_PROCESSES. */
pcb_t *process_at(uint32_t slot) {
    if (slot >= MAX_PROCESSES || !process_table[slot].in_use) {
        return NULL;
    }
    return &process_table[slot];
}

pcb_t *process_get_current(void) {
    return current;
}

void process_set_current(pcb_t *p) {
    current = p;
}

const char *process_state_name(proc_state_t state) {
    switch (state) {
        case PROC_TERMINATED: return "TERMINATED";
        case PROC_READY:      return "READY";
        case PROC_CURRENT:    return "CURRENT";
        case PROC_BLOCKED:    return "BLOCKED";
        default:              return "UNKNOWN";
    }
}

uint32_t process_count_state(proc_state_t state) {
    uint32_t n = (idle_pcb.state == state) ? 1u : 0u;
    for (uint32_t i = 0; i < MAX_PROCESSES; i++) {
        if (process_table[i].in_use && process_table[i].state == state) {
            n++;
        }
    }
    return n;
}

uint32_t process_count_active(void) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < MAX_PROCESSES; i++) {
        if (process_table[i].in_use && process_table[i].state != PROC_TERMINATED) {
            n++;
        }
    }
    return n;
}

void process_dump(void) {
    char num[16];
    serial_puts(" PID  NAME          STATE      PRI AGE Q  MAIL\n");
    serial_puts(" ---  ------------  ---------  --- --- -- ----\n");
    for (uint32_t i = 0; i < MAX_PROCESSES; i++) {
        pcb_t *p = &process_table[i];
        if (!p->in_use) {
            continue;
        }
        serial_puts(" ");
        serial_puts(itoa((uint32_t)p->pid, num, 10));
        serial_puts("    ");
        serial_puts(p->name);
        for (uint32_t k = strlen(p->name); k < 13; k++) {
            serial_putc(' ');
        }
        serial_puts(" ");
        serial_puts(process_state_name(p->state));
        for (uint32_t k = strlen(process_state_name(p->state)); k < 9; k++) {
            serial_putc(' ');
        }
        serial_puts("  ");
        serial_puts(itoa(p->priority, num, 10));
        serial_puts("   ");
        serial_puts(itoa(p->age, num, 10));
        serial_puts("   ");
        serial_puts(itoa(p->quantum_left, num, 10));
        serial_puts("   ");
        serial_puts(itoa(p->mail_count, num, 10));
        serial_puts("\n");
    }
    serial_puts("   0  null          CURRENT    1   0   --   --\n");
}

/* ------------------------------------------------------------------------ */
/* Bonus: inter-process communication                                        */
/* ------------------------------------------------------------------------ */

int ipc_send(pid_t pid, const char *msg) {
    pcb_t *p = process_get(pid);
    uint32_t slot;

    if (!p || !p->in_use || p->state == PROC_TERMINATED || !msg) {
        return -1;
    }
    if (p->mail_count >= IPC_SLOTS) {
        return -1;                       /* mailbox full */
    }
    slot = (p->mail_head + p->mail_count) % IPC_SLOTS;
    strncpy(p->mailbox[slot], msg, IPC_MSG_LEN - 1);
    p->mailbox[slot][IPC_MSG_LEN - 1] = '\0';
    p->mail_count++;
    return 0;
}

int ipc_recv(char *buf) {
    pcb_t *p = process_get_current();
    if (!p || !p->mail_count || !buf) {
        return -1;
    }
    strncpy(buf, p->mailbox[p->mail_head], IPC_MSG_LEN);
    p->mail_head = (p->mail_head + 1) % IPC_SLOTS;
    p->mail_count--;
    return 0;
}

uint32_t ipc_pending(pid_t pid) {
    pcb_t *p = process_get(pid);
    return (p && p->in_use) ? p->mail_count : 0;
}
