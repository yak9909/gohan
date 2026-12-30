#pragma once

// ソパカ終了試験用。プラグインメニューの実画面を開かず状態だけ代える。
namespace CTRPluginFramework {
class PluginMenu {
public:
    static PluginMenu *GetRunningInstance() { return nullptr; }
    bool IsOpen() const { return false; }
};
}
