/* process.h - Process manager interface
 *
 * Data model: a fixed process table of PCBs plus one separate PCB for the
 * idle/"null" process (pid 0). A process occupies a slot from creation until
 * its resources are reaped after termination.
 */
#ifndef PROCESS_H
#define PROCESS_H

#include "types.h"

#define PROC_NAME_LEN 24
#define PROC_HEAP_SIZE 256         /* bytes handed to each process at create */
#define IPC_SLOTS      4           /* bonus: small per-process mailbox       */
#define IPC_MSG_LEN    32

typedef int32_t pid_t;

/* CURRENT is the running state; READY and BLOCKED are not running.
   BLOCKED is the extra state used to demonstrate state transitions (bonus). */
typedef enum {
    PROC_TERMINATED = 0,
    PROC_READY,
    PROC_CURRENT,
    PROC_BLOCKED
} proc_state_t;

typedef struct pcb {
    bool_t         in_use;            /* slot allocated to a process          */
    pid_t        pid;               /* 0 is reserved for the idle process   */
    char         name[PROC_NAME_LEN];
    proc_state_t state;
    uint32_t    *stack_top;         /* one-past-end of the owned stack      */
    uint32_t     esp;                /* saved stack pointer for switching    */
    uint32_t     ebp;                /* saved frame pointer (bookkeeping)    */
    void        *heap;               /* heap block owned by this process     */
    uint32_t     priority;           /* base priority (1..7)                 */
    uint32_t     age;                /* aging counter maintained by scheduler*/
    uint32_t     quantum_left;       /* ticks remaining in this time slice   */
    int32_t      exit_code;
    bool_t         reap_pending;       /* resources freed on next schedule pass*/
    void       (*entry)(void);       /* function the process executes        */

    /* Bonus: inter-process communication (bounded mailbox). */
    char         mailbox[IPC_SLOTS][IPC_MSG_LEN];
    uint32_t     mail_head;
    uint32_t     mail_count;
} pcb_t;

/* --- Lifecycle ---------------------------------------------------------- */
void   process_init(void);
pid_t  process_create(const char *name, void (*entry)(void), uint32_t priority);
int    process_terminate(pid_t pid);
void   process_reap(void);          /* free resources of terminated PCBs     */

/* --- State transitions -------------------------------------------------- */
int    process_set_state(pid_t pid, proc_state_t state);
int    process_block(pid_t pid);
int    process_unblock(pid_t pid);

/* --- Utility / query functions ------------------------------------------ */
pcb_t       *process_get(pid_t pid);
pcb_t       *process_at(uint32_t slot);   /* by table slot, not by pid */
pcb_t       *process_get_current(void);
void         process_set_current(pcb_t *p);
const char  *process_state_name(proc_state_t state);
uint32_t     process_count_state(proc_state_t state);
uint32_t     process_count_active(void);
void         process_dump(void);

/* --- Bonus: IPC ---------------------------------------------------------- */
int      ipc_send(pid_t pid, const char *msg);
int      ipc_recv(char *buf);
uint32_t ipc_pending(pid_t pid);

#endif
