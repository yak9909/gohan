/* 漢字変換のコードを、専用のスタックに切り替えて呼ぶ。 */
.syntax unified
.arch armv6k
.fpu vfp
.arm
.section .text.gohan_kanji_call, "ax", %progbits
.align 2
.global gohan_kanji_call
.type gohan_kanji_call, %function
/* r0 = 入口、r1 = スタックの上端、r2 = 引数 6 語。5・6 番目の引数はスタックで渡す。 */
gohan_kanji_call:
    push {r4-r11, lr}
    sub sp, sp, #4
    vpush {d8-d15}
    vmrs r3, fpscr
    push {r3, r12}
    mov r4, sp
    mov r12, r0
    mov r5, r2
    bic sp, r1, #7
    sub sp, sp, #8
    ldr r0, [r5, #16]
    ldr r1, [r5, #20]
    str r0, [sp]
    str r1, [sp, #4]
    ldm r5, {r0-r3}
    blx r12
    mov sp, r4
    pop {r3, r12}
    vmsr fpscr, r3
    vpop {d8-d15}
    add sp, sp, #4
    pop {r4-r11, pc}
.size gohan_kanji_call, .-gohan_kanji_call

/* 書いたコードを実行できるように、データと命令のキャッシュを揃える。 */
.section .text.gohan_kanji_sync, "ax", %progbits
.align 2
.global gohan_kanji_sync
.type gohan_kanji_sync, %function
gohan_kanji_sync:
    push {r4, lr}
    svc #0x92
    svc #0x94
    pop {r4, pc}
.size gohan_kanji_sync, .-gohan_kanji_sync
.section .note.GNU-stack,"",%progbits
