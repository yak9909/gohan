#pragma once
#include "core/feature.hpp"
#include "menu/binding.hpp"
#include <span>
#include <string>

// セーブのバックアップと復元。作りは docs/design/backup.md。
namespace gohan::features::backup {
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
#ifndef __3DS__
inline std::string testRoot; // PC の試験で、SD の代わりに使うフォルダ
#endif
void ReleaseForExit(); // 作業の管理が止まった後に、開いたままのセーブデータを閉じる
void StopForExit(); // 作業の管理が止まる前に、長い写しをやめさせる
} // namespace gohan::features::backup
