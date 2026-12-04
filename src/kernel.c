/* kernel.c - Boot kernel, demo processes and the idle ("null") shell
 *
 * Boot sequence:
 *   serial -> memory manager -> scheduler/process manager -> demo processes
 *   -> scheduler_start() (first context switch) -> idle shell loop
 *
 * The shell runs in the idle process (pid 0). Worker processes run the same
 * body; each uses its own stack and the first word of its own heap block as a
 * private run counter, which also demonstrates per-process heap ownership.
 */
#include "types.h"
#include "serial.h"
#include "string.h"
#include "memory.h"
#include "process.h"
#include "scheduler.h"

#define MAX_INPUT 128

/* ------------------------------------------------------------------------ */
/* Worker process body                                                       */
/* ------------------------------------------------------------------------ */

static void worker_entry(void) {
    pcb_t *self = process_get_current();
    uint32_t *runs = self ? (uint32_t *)self->heap : NULL;
    char num[16];
    char msg[IPC_MSG_LEN];

    while (1) {
        if (runs) {
            (*runs)++;
        }
        serial_puts("[");
        serial_puts(self ? self->name : "?");
        serial_puts("#");
        serial_puts(itoa(runs ? *runs : 0, num, 10));
        serial_puts("] running");

        if (ipc_recv(msg) == 0) {
            serial_puts(" <- ");
            serial_puts(msg);
        }
        serial_puts("\n");

        scheduler_yield();              /* cooperative time slice boundary */
    }
}

/* ------------------------------------------------------------------------ */
/* Tiny command parser (no libc available)                                   */
/* ------------------------------------------------------------------------ */

static char *next_token(char **cursor) {
    char *s = *cursor;
    char *start;

    while (*s == ' ') {
        s++;
    }
    if (!*s) {
        *cursor = s;
        return NULL;
    }
    start = s;
    while (*s && *s != ' ') {
        s++;
    }
    if (*s) {
        *s = '\0';
        s++;
    }
    *cursor = s;
    return start;
}

static uint32_t str_to_uint(const char *s) {
    uint32_t value = 0;
    while (*s >= '0' && *s <= '9') {
        value = value * 10u + (uint32_t)(*s - '0');
        s++;
    }
    return value;
}

static void print_help(void) {
    serial_puts("Commands:\n");
    serial_puts("  help              show this list\n");
    serial_puts("  ps                process table\n");
    serial_puts("  mem               memory manager statistics\n");
    serial_puts("  sched             scheduler policy and queues\n");
    serial_puts("  create <name>     spawn a worker process\n");
    serial_puts("  kill <pid>        terminate a process\n");
    serial_puts("  block <pid>       move a process to BLOCKED\n");
    serial_puts("  unblock <pid>     move it back to READY\n");
    serial_puts("  quantum <ticks>   set the time quantum\n");
    serial_puts("  msg <pid> <text>  send an IPC message\n");
    serial_puts("  yield             force a context switch\n");
    serial_puts("  clear             clear the screen (scroll)\n");
}

static void handle_command(char *line) {
    char *cursor = line;
    char *cmd = next_token(&cursor);
    char *arg;
    char num[16];
    pid_t pid;

    if (!cmd) {
        return;
    }
    if (strcmp(cmd, "help") == 0) {
        print_help();
    } else if (strcmp(cmd, "ps") == 0) {
        process_dump();
    } else if (strcmp(cmd, "mem") == 0) {
        mem_dump();
    } else if (strcmp(cmd, "sched") == 0) {
        scheduler_dump();
    } else if (strcmp(cmd, "create") == 0) {
        arg = next_token(&cursor);
        if (!arg) {
            serial_puts("usage: create <name>\n");
            return;
        }
        pid = process_create(arg, worker_entry, 1);
        if (pid < 0) {
            serial_puts("create failed: no free process slot or stack\n");
        } else {
            serial_puts("created '"); serial_puts(arg);
            serial_puts("' with pid ");
            serial_puts(itoa((uint32_t)pid, num, 10));
            serial_puts("\n");
        }
    } else if (strcmp(cmd, "kill") == 0) {
        arg = next_token(&cursor);
        if (!arg) {
            serial_puts("usage: kill <pid>\n");
            return;
        }
        pid = (pid_t)str_to_uint(arg);
        if (process_terminate(pid) == 0) {
            serial_puts("terminated pid ");
            serial_puts(itoa((uint32_t)pid, num, 10));
            serial_puts("\n");
        } else {
            serial_puts("no such live process\n");
        }
    } else if (strcmp(cmd, "block") == 0) {
        arg = next_token(&cursor);
        if (!arg || process_block((pid_t)str_to_uint(arg)) != 0) {
            serial_puts("cannot block that process\n");
        } else {
            serial_puts("blocked pid "); serial_puts(arg); serial_puts("\n");
        }
    } else if (strcmp(cmd, "unblock") == 0) {
        arg = next_token(&cursor);
        if (!arg || process_unblock((pid_t)str_to_uint(arg)) != 0) {
            serial_puts("cannot unblock that process\n");
        } else {
            serial_puts("unblocked pid "); serial_puts(arg); serial_puts("\n");
        }
    } else if (strcmp(cmd, "quantum") == 0) {
        arg = next_token(&cursor);
        if (!arg) {
            serial_puts("usage: quantum <ticks>\n");
            return;
        }
        scheduler_set_quantum(str_to_uint(arg));
        serial_puts("quantum = ");
        serial_puts(itoa(scheduler_get_quantum(), num, 10));
        serial_puts(" ticks\n");
    } else if (strcmp(cmd, "msg") == 0) {
        arg = next_token(&cursor);
        if (arg) {
            pid = (pid_t)str_to_uint(arg);
            while (*cursor == ' ') {
                cursor++;
            }
            if (ipc_send(pid, cursor) == 0) {
                serial_puts("message queued for pid ");
                serial_puts(itoa((uint32_t)pid, num, 10));
                serial_puts("\n");
            } else {
                serial_puts("mailbox full or unknown pid\n");
            }
        } else {
            serial_puts("usage: msg <pid> <text>\n");
        }
    } else if (strcmp(cmd, "yield") == 0) {
        scheduler_yield();
    } else if (strcmp(cmd, "clear") == 0) {
        for (uint32_t i = 0; i < 30; i++) {
            serial_puts("\n");
        }
    } else {
        serial_puts("unknown command: ");
        serial_puts(cmd);
        serial_puts(" (try 'help')\n");
    }
}

/* ------------------------------------------------------------------------ */
/* Kernel entry point                                                        */
/* ------------------------------------------------------------------------ */

void kmain(void) {
    char input[MAX_INPUT];
    int pos = 0;

    serial_init();
    mem_init();
    scheduler_init();

    serial_puts("\n");
    serial_puts("========================================\n");
    serial_puts("    kacchiOS - Minimal Baremetal OS\n");
    serial_puts("========================================\n");
    serial_puts("Memory manager  : heap + per-process stacks\n");
    serial_puts("Process manager : table, states, IPC\n");
    serial_puts("Scheduler       : priority + aging, RR, quantum\n\n");

    /* Seed a few processes so the context switch is visible immediately.
       beta starts with a higher priority; aging lets alpha/gamma catch up. */
    if (process_create("alpha", worker_entry, 1) < 0 ||
        process_create("beta", worker_entry, 2) < 0 ||
        process_create("gamma", worker_entry, 1) < 0) {
        serial_puts("warning: could not create all demo processes\n");
    }
    serial_puts("Starting scheduler...\n\n");
    scheduler_start();                  /* first context switch happens here */

    /* This point is reached again whenever the idle process is dispatched. */
    serial_puts("idle shell ready - type 'help' for commands\n");

    while (1) {
        serial_puts("kacchiOS> ");
        pos = 0;

        while (1) {
            char c = serial_getc();
            if (c == '\r' || c == '\n') {
                input[pos] = '\0';
                serial_puts("\n");
                break;
            } else if ((c == '\b' || c == 0x7F) && pos > 0) {
                pos--;
                serial_puts("\b \b");
            } else if (c >= 32 && c < 127 && pos < MAX_INPUT - 1) {
                input[pos++] = c;
                serial_putc(c);
            }
        }

        if (pos > 0) {
            handle_command(input);
        }
        scheduler_yield();              /* idle voluntarily shares the CPU */
    }

    for (;;) {
        __asm__ volatile ("hlt");
    }
}
