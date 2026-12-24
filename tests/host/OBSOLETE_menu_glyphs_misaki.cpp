#error "古い試験です。使わないでください（理由は下）"
// 古い理由: 日本語の字は 2026-12-10 からゲームの書体で描く。ここで調べる主の表は、廃止した美咲ゴシック（PC の代役）の物なので、
// ゲームの書体にある字でも「無い」と判定する（2026-12-24 に「控」で起きた）。
// 代わり: 字の有無は tools/game_glyphs.py と tools/check.py。場面と予算は tests/host/test_menu_scenes.cpp。

void AuditDefinitions() {
    // 定義中の全ての文言を 1 字ずつ、主の書体の幅（MeasureText(字, 1, Font::Main)）が 0 でないかと見ていた。
    AuditSurface definitions;
    for (const auto &item : kMenuItems) {
        definitions.Text(0, 0, item.label, 0);
        definitions.Text(0, 0, item.desc, 0);
        for (unsigned i = 0; i < item.option_count; ++i) definitions.Text(0, 0, item.options[i], 0);
    }
    assert(missing.empty());
}
