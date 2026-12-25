#pragma once
#include "core/format.hpp"
#include <cstddef>
#include <cstdint>

// ゲームが止まった時の記録（文字のファイル）を組み立てる。ゲームにも OS にも触らず、PC で試験する。
// 1 行に 1 つ、「名前 値…」の形。PC の道具が読んで、番地を関数の名前へ直す。
namespace gohan::core::crash {
enum class Kind : std::uint8_t { Fetch, Data, Undefined, Vfp, Unknown }; // 実行できない所へ飛んだ・読み書きできない所に触った・知らない命令・小数の計算
struct Fault {
    Kind kind = Kind::Unknown;
    std::uint32_t status = 0, address = 0, vfp = 0; // address: Data の時、触ろうとした番地
    std::uint32_t registers[17]{};                  // r0〜r12、sp、lr、pc、cpsr
    std::uint32_t Sp() const { return registers[13]; }
    std::uint32_t Lr() const { return registers[14]; }
    std::uint32_t Pc() const { return registers[15]; }
};
struct Region { std::uint32_t base = 0, size = 0, permissions = 0, state = 0; }; // permissions: 1 読む・2 書く・4 実行
// メモリの見方。読めない所は、読む前に region で分かる。
struct Memory {
    bool (*region)(std::uint32_t address, Region &out);
    std::uint32_t (*word)(std::uint32_t address);
};
// 自分のコードの範囲と、その中身の印（どのビルドかを PC で見分ける）。ゲーム本体の先頭と、モジュールが読み込まれる範囲の終わり。
struct Plugin { std::uint32_t begin = 0, end = 0, crc = 0, game = 0, modules_end = 0; };
struct Date { unsigned year, month, day, hour, minute, second; };
Date DateOf(std::uint64_t milliseconds_since_1900);
std::uint32_t Crc32(const std::uint8_t *data, std::size_t size);
bool Readable(const Memory &, std::uint32_t address, std::uint32_t bytes);

enum class Place : std::uint8_t { Plugin, Game, Module, Elsewhere };
Place PlaceOf(const Memory &, const Plugin &, std::uint32_t address);

// 記録の本体。room は今の部屋の番号、frame は最後のコマの番号。
void Write(TextWriter &, const Fault &, const Memory &, const Plugin &, const Date &, unsigned room);
} // namespace gohan::core::crash
