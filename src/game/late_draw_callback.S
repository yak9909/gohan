/* 1 つの Scene を描き終えた所（関数の途中）から呼ぶ。呼び出し元の全部のレジスタを保存し、描いた Scene の文脈（r10）を渡す。 */
.syntax unified
.arch armv6k
.arm
.fpu vfp
.section .text.gohan_late_draw_callback, "ax", %progbits
.align 2
.global gohan_late_draw_callback
.type gohan_late_draw_callback, %function
gohan_late_draw_callback:
    push {r0-r12, lr}
    mrs r0, cpsr
    vmrs r1, fpscr
    push {r0, r1}
    vpush {d0-d15}
    mov r0, r10
    bl gohan_dispatch_late_draw
    vpop {d0-d15}
    pop {r0, r1}
    vmsr fpscr, r1
    msr cpsr_f, r0
    pop {r0-r12, lr}
    bx lr
.size gohan_late_draw_callback, .-gohan_late_draw_callback
.section .note.GNU-stack, "", %progbits
