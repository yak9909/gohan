/* ネットワーク側の通常処理に先立ち、レジスタと旗を保って短い処理だけを行う。 */
.syntax unified
.arch armv6k
.arm
.fpu vfp
.section .text.gohan_island_search_callback, "ax", %progbits
.align 2
.global gohan_island_search_callback
.type gohan_island_search_callback,%function
gohan_island_search_callback:
    push {r0-r12, lr}
    mrs r0, cpsr
    vmrs r1, fpscr
    push {r0, r1}
    vpush {d0-d15}
    ldr r0, [sp, #136]
    bl gohan_island_search_dispatch
    vpop {d0-d15}
    pop {r0, r1}
    vmsr fpscr, r1
    msr cpsr_f, r0
    pop {r0-r12, lr}
    bx lr
.size gohan_island_search_callback, .-gohan_island_search_callback
.section .note.GNU-stack,"",%progbits
