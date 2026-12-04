/* scheduler.h - Scheduler interface */
#ifndef SCHEDULER_H
#define SCHEDULER_H

#include "types.h"

void     scheduler_init(void);        /* initialise process manager + policy */
void     scheduler_start(void);       /* dispatch the first process          */
void     scheduler_yield(void);       /* voluntary / quantum-expired switch  */
void     scheduler_set_quantum(uint32_t ticks);
uint32_t scheduler_get_quantum(void);
void     scheduler_dump(void);        /* serial debug output                 */

/* Low-level context switch implemented in context_switch.S.
 * old_esp_slot: address of a uint32_t that receives the outgoing ESP.
 * new_esp:      the saved ESP of the process to resume. */
void context_switch(uint32_t *old_esp_slot, uint32_t new_esp);

#endif
