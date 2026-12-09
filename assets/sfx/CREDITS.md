# 効果音の出典

デスクトップのマウスの音（クリック・ホイール・置く・擦る）。どれも Freesound の CC0（Creative Commons 0、著作権の放棄）の録音から、
`tools/sfx_cut.py` で切り出して 32 kHz・モノラル・16 ビットにした物。音量をそろえ、低い雑音を削り、端をフェードした。
元にしたのは各ページの高音質のプレビュー（ogg）。

| ファイル | 元の録音 | 作者 | ライセンス |
|---|---|---|---|
| click_down_0/1・click_up_0/1 | [Mouse Clicks](https://freesound.org/people/Ezcah/sounds/208204/)（0.11 s・3.20 s 付近の押す・離すの組） | Ezcah | CC0 |
| wheel_0/1 | [Mouse - Clicks & Scroll Wheel.wav](https://freesound.org/people/mrfineppine/sounds/244651/)（11.79 s・13.56 s 付近の刻み） | mrfineppine | CC0 |
| place | [Moving mouse on mousepad](https://freesound.org/people/_ava/sounds/673709/)（42.83 s 付近の単発） | _ava | CC0 |
| slide_soft | 同上（58.20 s から 300 ms） | _ava | CC0 |
| slide_hard | [MousePadSlides.wav](https://freesound.org/people/Kragnour/sounds/474801/)（6.90 s から 300 ms） | Kragnour | CC0 |

切り出しの値は `tools/sfx_cut.py` の `CUTS` にある。差し替える時は、元の録音を同じ名前で置いて実行する。
