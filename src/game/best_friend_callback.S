/* 元の引数、戻り先と旗を保ち、純正停止の入口に戻る。 */
.syntax unified
.arch armv6k
.arm
.fpu vfp
.section .text.gohan_best_friend_stop_callback, "ax", %progbits
.align 2
.global gohan_best_friend_stop_callback
.type gohan_best_friend_stop_callback,%function
gohan_best_friend_stop_callback:
    push {r0-r12, lr}
    mrs r3, cpsr
    vmrs r2, fpscr
    push {r2, r3}
    vpush {d0-d15}
    ldr r2, [sp, #188]
    bl gohan_best_friend_stop
    vpop {d0-d15}
    pop {r2, r3}
    vmsr fpscr, r2
    msr cpsr_f, r3
    pop {r0-r12, lr}
    push {r4-r6, lr}
    ldr pc, =0x00628BAC
.size gohan_best_friend_stop_callback, .-gohan_best_friend_stop_callback
.section .note.GNU-stack,"",%progbits
