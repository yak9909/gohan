/* 通常の呼び出しには余分な戻り枠を残さない。予約時に限り純正のID経路を選ぶ。 */
.syntax unified
.arch armv6k
.arm
.section .text.gohan_island_join_callback, "ax", %progbits
.align 2
.global gohan_island_join_callback
.type gohan_island_join_callback,%function
gohan_island_join_callback:
    push {r0, r1, r2, lr}
    bl gohan_island_join_route
    cmn r0, #1
    beq 1f
    add sp, sp, #12
    pop {pc}
1:
    pop {r0, r1, r2, lr}
    push {r4-r10, lr}
    ldr pc, =0x005122D8
.size gohan_island_join_callback, .-gohan_island_join_callback
.section .note.GNU-stack,"",%progbits