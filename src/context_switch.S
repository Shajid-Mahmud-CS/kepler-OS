/* context_switch.S - Minimal cooperative context switch for 32-bit x86
 *
 * C prototype:
 *   void context_switch(uint32_t *old_esp_slot, uint32_t new_esp);
 *
 * We follow the i386 C calling convention: only callee-saved registers
 * (EBX, ESI, EDI, EBP) and ESP need preserving across a call. Caller-saved
 * registers are the caller's responsibility, so the compiler does not expect
 * them to survive.
 *
 * On entry the stack looks like (high -> low):
 *   return address, old_esp_slot, new_esp
 *
 * After saving, *old_esp_slot points at the saved EDI slot and the frame laid
 * out on the stack is (low -> high):
 *   EDI, ESI, EBX, EBP, return address
 *
 * process_create() fabricates exactly this frame on a new process stack.
 */
.section .text
.global context_switch
.type context_switch, @function

context_switch:
    pushl %ebp
    movl  %esp, %ebp
    pushl %ebx
    pushl %esi
    pushl %edi

    movl  8(%ebp), %eax        /* eax = &old->esp */
    movl  %esp, (%eax)         /* save outgoing ESP */

    movl  12(%ebp), %esp       /* load incoming ESP */
    popl  %edi
    popl  %esi
    popl  %ebx
    popl  %ebp
    ret                        /* resume the incoming context */

.size context_switch, .-context_switch
