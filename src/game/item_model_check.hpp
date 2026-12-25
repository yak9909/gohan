#pragma once
#include "game/preview_pose.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>

// SD から読んだ bcres を、ゲームに渡す前に調べる。ゲームの組み立ては中身を疑わないので、欠けた物や足りないメモリは描画で落ちる。
// 番号はファイルの先頭からの位置。欄の値は、その欄からの相対。
namespace gohan::game::item_model {
struct Report {
    const char *problem = nullptr; // 使えない理由。nullptr なら使える
    bool skeletal = false;
    bool player_lut = false; // プレイヤーの側の共有の LUT が要る
    bool uneven_stride = false; // 断った理由が頂点の刻みで、直せば使えるかもしれない
    unsigned models = 0, meshes = 0, materials = 0, shapes = 0, bones = 0, material_anims = 0;
    std::uint32_t need = 0; // 組み立てに使うメモリの上限（ファイル本体は別）
    model_preview::Stage stage = model_preview::Stage::Plain; // 使う LUT から見た、カタログの見本の見せ方
    bool posed = false;     // 置いた時の姿勢の、骨のアニメを持つ
};
class Cgfx {
  public:
    static constexpr std::uint32_t Skeletal = 0x40000092, Plain = 0x40000012;
    Cgfx(const std::uint8_t *data, std::size_t size) : data_(data), size_(size) {}
    bool Fits(std::size_t at, std::size_t bytes) const { return at <= size_ && bytes <= size_ - at; }
    std::uint32_t Word(std::size_t at) const {
        std::uint32_t v = 0;
        if (Fits(at, 4)) std::memcpy(&v, data_ + at, 4);
        return v;
    }
    unsigned Byte(std::size_t at) const { return Fits(at, 1) ? data_[at] : 0; }
    unsigned Half(std::size_t at) const { return Byte(at) | Byte(at + 1) << 8; }
    // 相対をたどる。0 か、4 の倍数でない所・ファイルの外なら 0。後の方は Broken に残る（ゲームは、0 でなければ疑わずにたどる）。
    std::size_t Follow(std::size_t at) const {
        const auto step = static_cast<std::int32_t>(Word(at));
        if (!step) return 0;
        const auto to = static_cast<long long>(at) + step;
        if (to > 0 && !(to & 3) && Fits(static_cast<std::size_t>(to), 4)) return static_cast<std::size_t>(to);
        broken_ = true;
        return 0;
    }
    const char *Text(std::size_t at) const { // 終わりの 0 まで中にある時だけ。文字は 4 の倍数でない所からも始まる
        const auto start = static_cast<long long>(at) + static_cast<std::int32_t>(Word(at));
        if (!Word(at) || start <= 0 || !Fits(static_cast<std::size_t>(start), 1)) return nullptr;
        return std::memchr(data_ + start, 0, size_ - std::size_t(start)) ? reinterpret_cast<const char *>(data_ + start) : nullptr;
    }
    bool Broken() const { return broken_; }
    struct Dictionary { std::size_t at = 0; unsigned count = 0; bool ok = true; };
    // field: 個数の欄。次の語が辞書への相対。
    Dictionary Dict(std::size_t field) const {
        Dictionary d;
        d.count = Word(field);
        if (!d.count) return d;
        d.at = Follow(field + 4);
        d.ok = d.count <= 1024 && d.at && Fits(d.at, 0x1C + 16 * std::size_t(d.count)) && !std::memcmp(data_ + d.at, "DICT", 4) && Word(d.at + 8) == d.count;
        return d;
    }
    const char *Name(const Dictionary &d, unsigned i) const { return Text(d.at + 0x1C + 16 * i + 8); }
    std::size_t Value(const Dictionary &d, unsigned i) const { return Follow(d.at + 0x1C + 16 * i + 12); }
    // ゲームと同じ、木をたどる探し方。順に比べると、木のこわれた辞書を見落とす。
    std::size_t Find(const Dictionary &d, const char *name) const {
        if (!d.ok || !d.count || !name) return 0;
        const auto length = std::strlen(name);
        const auto node = [&](unsigned i) { return d.at + 0x0C + 16 * std::size_t(i); }; // 0 番は根
        const auto next = [&](unsigned i, bool right) { return Word(node(i) + 4) >> (right ? 16 : 0) & 0xFFFF; };
        unsigned from = 0, to = next(0, false);
        for (unsigned steps = 0; to <= d.count && steps <= d.count; ++steps) {
            const auto bit = Word(node(to));
            if (Word(node(from)) <= bit) {
                const char *found = to ? Name(d, to - 1) : nullptr;
                return found && !std::strcmp(found, name) ? Value(d, to - 1) : 0;
            }
            from = to;
            to = next(to, bit / 8 < length && (static_cast<unsigned char>(name[bit / 8]) >> (bit & 7) & 1));
        }
        return 0;
    }
    // LUT の辞書に、この名前の表があるか。
    bool HasLut(const char *file, const char *table) const {
        const auto lut = Find(Dict(0x2C), file);
        return lut && Find(Dict(lut + 24), table);
    }
    bool Magic(std::size_t at, const char *text) const { return Fits(at, 4) && !std::memcmp(data_ + at, text, 4); }

  private:
    const std::uint8_t *data_;
    std::size_t size_;
    mutable bool broken_ = false;
};
constexpr unsigned MaxUsage = 8; // 頂点の値の用途の番号
constexpr unsigned MaxMeshes = 16, MaxMaterials = 8, MaxBones = 32;

// 頂点の値の 1 要素の大きさ。知らない種類は 0。
constexpr unsigned ElementSize(std::uint32_t type) { return type == 5126 ? 4 : type == 5122 ? 2 : type == 5120 || type == 5121 ? 1 : 0; }
// 1 頂点の正しい大きさ（刻み）。GPU は並びの一覧から大きさを決めていて、「中身を、いちばん大きい型にそろえた大きさ」と違うと止まる。
// 余っていても止まるので、倍数であるだけでは足りない。元のモデルは全部この大きさで、中に空きも無い。読めないか、中に空きや重なりがあれば stride は 0。
struct VertexShape { unsigned stride = 0, end = 0; }; // end: 中身の終わり
inline VertexShape ReadVertex(const Cgfx &f, std::size_t stream) {
    const unsigned parts = f.Word(stream + 40);
    const auto list = parts && parts <= 16 ? f.Follow(stream + 44) : 0;
    unsigned unit = 0, sum = 0, end = 0;
    for (unsigned q = 0; q < parts; ++q) {
        const auto part = list ? f.Follow(list + 4 * q) : 0;
        const unsigned size = part ? ElementSize(f.Word(part + 36)) : 0, count = f.Word(part + 40), offset = f.Word(part + 48);
        if (!size || count - 1 > 3 || offset > 255 || offset % size) return {};
        unit = std::max(unit, size);
        sum += size * count;
        end = std::max(end, offset + size * count);
    }
    if (!unit || sum != end) return {};
    return {(end + unit - 1) / unit * unit, end};
}

// 組み立てに使う量。元のモデル 778 本を組み立てて測った値を、どれも上回るように決めた。
constexpr std::uint32_t Need(unsigned meshes, unsigned materials, unsigned shapes, unsigned bones, bool skeletal) {
    return 2600 + 420 * shapes + 200 * meshes + 620 * materials + 280 * bones + (skeletal ? 900 : 0);
}

// アニメを付けるための一覧。ゲームは、書いてある名前の材質や骨が無いと落ちる。
inline bool GroupsFit(const Cgfx &f, std::size_t model, const Cgfx::Dictionary &materials, const Cgfx::Dictionary &bones, unsigned meshes) {
    const auto groups = f.Dict(model + 40), nodes = f.Dict(model + 204);
    if (!groups.ok || !nodes.ok || groups.count > 8) return false;
    for (unsigned g = 0; g < groups.count; ++g) {
        const auto group = f.Value(groups, g);
        if (!group || !f.Name(groups, g) || f.Word(group) != 0x80000000) return false;
        const auto members = f.Dict(group + 16);
        const unsigned operations = f.Word(group + 24);
        const auto list = operations ? f.Follow(group + 28) : 0;
        if (!members.ok || operations > 16 || (operations && (!list || !f.Fits(list, 4 * operations)))) return false;
        for (unsigned i = 0; i < members.count; ++i) {
            const auto member = f.Value(members, i);
            if (!member || !f.Fits(member, 36) || f.Word(member + 24) || f.Word(member + 12) >= (operations ? operations : 1u)) return false;
            const auto offset = f.Word(member + 8), type = f.Word(member + 16);
            constexpr std::uint32_t Forms[] = {0x40000000, 0x08000000, 0, 0x20000000, 0, 0x80000000, 0x10000000, 0x01000000, 0x00080000}; // 0 = 元のモデルに無い種類
            if (type >= std::size(Forms) || !Forms[type] || f.Word(member) != Forms[type]) return false;
            switch (type) {
            case 0: // 骨
                if (!f.Find(bones, f.Text(member + 28))) return false;
                break;
            case 1: case 3: case 5: // 材質の中の値
                if (const auto material = f.Find(materials, f.Text(member + 28)); !material || offset >= 0x400 || f.Word(member + 20) > 16 ||
                    (type != 1 && f.Word(member + 32) > 2) || (type == 3 && !f.Follow(material + 628 + 4 * f.Word(member + 32)))) return false;
                break;
            case 6: // モデルの表示
                if (f.Word(member + 20) > 1) return false;
                break;
            case 7: // メッシュの表示
                if (f.Word(member + 28) >= meshes || offset >= 0x100) return false;
                break;
            case 8: // 名前つきのメッシュの表示
                if (!f.Find(nodes, f.Text(member + 28))) return false;
                break;
            default: return false;
            }
        }
    }
    return true;
}
// 1 つ目の骨のアニメを、見本に付けてよいか。だめでも、モデルは使える。
inline bool PoseFits(const Cgfx &f, const Cgfx::Dictionary &animations) {
    const auto a = animations.count ? f.Value(animations, 0) : 0;
    if (!a || !f.Magic(a, "CANM") || !f.Fits(a, 40) || !f.Text(a + 8) || !f.Text(a + 12)) return false;
    const auto members = f.Dict(a + 24);
    if (!members.ok || !members.count || members.count > MaxBones) return false;
    for (unsigned i = 0; i < members.count; ++i) {
        // 骨ごとの欄: 種類の旗・骨の名前・5・拡大と回転と位置（9 つの数）。値が動かない形だけを使う。回転が大きすぎると、ゲームの計算が終わらない。
        constexpr std::uint32_t Still[] = {0x0040EFC0, 0x03F801C0, 0x037821C0}, Transform = 5; // 元の傘にある 3 通り
        const auto member = f.Value(members, i);
        if (!member || !f.Name(members, i) || !f.Fits(member, 48) || std::find(std::begin(Still), std::end(Still), f.Word(member)) == std::end(Still) || !f.Text(member + 4) || f.Word(member + 8) != Transform) return false;
        for (unsigned k = 0; k < 9; ++k) {
            float v;
            const auto word = f.Word(member + 12 + 4 * k);
            std::memcpy(&v, &word, 4);
            if (!(v > -1000 && v < 1000)) return false;
        }
    }
    return !f.Broken();
}
// shared_lut(ファイル名, 表の名前): ゲームが共有で読んでいる LUT にあるか。0 = 無い、1 = アイテムの側、2 = プレイヤーの側だけ。
template <class SharedLut> Report Check(const std::uint8_t *data, std::size_t size, SharedLut shared_lut) {
    Report r;
    const auto bad = [&](const char *why) { r.problem = why; return r; };
    const Cgfx f(data, size);
    if (!data || size < 0xA0 || !f.Magic(0, "CGFX")) return bad("bcres ではありません");
    if (f.Word(8) != 0x05000000 || f.Word(0x0C) > size || !f.Magic(0x14, "DATA")) return bad("形式の版か長さが合いません");
    Cgfx::Dictionary all[16];
    for (unsigned i = 0; i < 16; ++i) if (all[i] = f.Dict(0x1C + 8 * i); !all[i].ok) return bad("中の一覧がこわれています");
    const auto &models = all[0], &textures = all[1];
    r.models = models.count;
    r.material_anims = all[10].count;
    if (!models.count) return bad("モデルが入っていません");
    for (unsigned i = 0; i < textures.count; ++i) {
        const auto t = f.Value(textures, i);
        if (!t || !f.Name(textures, i) || f.Word(t) != 0x20000011) return bad("使えない種類の画像があります");
        const auto image = f.Follow(t + 56);
        const auto pixels = image ? f.Follow(image + 12) : 0;
        if (!pixels || !f.Fits(pixels, f.Word(image + 8))) return bad("画像の中身が足りません");
    }
    for (unsigned n = 0; n < models.count; ++n) {
        const auto m = f.Value(models, n);
        if (!m || !f.Name(models, n) || !f.Magic(m + 4, "CMDL") || !f.Fits(m, 224)) return bad("モデルがこわれています");
        const auto type = f.Word(m);
        if (type != Cgfx::Skeletal && type != Cgfx::Plain) return bad("使えない種類のモデルです");
        const bool skeletal = type == Cgfx::Skeletal;
        const unsigned meshes = f.Word(m + 180), shapes = f.Word(m + 196);
        const auto materials = f.Dict(m + 188);
        if (!materials.ok || !meshes || !shapes || !materials.count) return bad("形か材質がありません");
        if (meshes > MaxMeshes || shapes > MaxMeshes || materials.count > MaxMaterials) return bad("メッシュは16、材質は8までです");
        unsigned bones = 0;
        Cgfx::Dictionary bone_names;
        if (skeletal) {
            const auto skeleton = f.Follow(m + 224);
            const auto dict = skeleton ? f.Dict(skeleton + 24) : Cgfx::Dictionary{};
            if (!skeleton || !dict.ok || !dict.count) return bad("骨がありません");
            if (dict.count > MaxBones) return bad("骨は32本までです");
            bones = dict.count;
            bone_names = dict;
            for (unsigned i = 0; i < bones; ++i) if (!f.Value(dict, i) || !f.Name(dict, i)) return bad("骨がこわれています");
        }
        const auto mesh_list = f.Follow(m + 184), shape_list = f.Follow(m + 200);
        if (!mesh_list || !shape_list || !f.Fits(mesh_list, 4 * meshes) || !f.Fits(shape_list, 4 * shapes)) return bad("形の一覧がこわれています");
        for (unsigned i = 0; i < meshes; ++i) {
            const auto mesh = f.Follow(mesh_list + 4 * i);
            if (!mesh || !f.Fits(mesh, 0x24) || f.Word(mesh + 0x18) >= shapes || f.Word(mesh + 0x1C) >= materials.count) return bad("メッシュの番号が合いません");
        }
        for (unsigned i = 0; i < shapes; ++i) {
            const auto shape = f.Follow(shape_list + 4 * i);
            if (!shape || f.Word(shape) != 0x10000001) return bad("使えない種類の形です");
            const unsigned sets = f.Word(shape + 44), streams = f.Word(shape + 56);
            const auto set_list = f.Follow(shape + 48), stream_list = f.Follow(shape + 60);
            if (!sets || !streams || sets > 64 || streams > 16 || !set_list || !stream_list) return bad("頂点がありません");
            unsigned vertices = 0x10000; // 面の番号は 16 ビットまで
            for (unsigned k = 0; k < streams; ++k) {
                const auto stream = f.Follow(stream_list + 4 * k);
                if (!stream) return bad("頂点の一覧がこわれています");
                if (f.Word(stream) == 0x80000000) { // 全部の頂点で同じ値の物は、中身を持たない
                    if (f.Word(stream + 4) > MaxUsage || f.Word(stream + 8) != 1) return bad("頂点の一覧がこわれています");
                    continue;
                }
                const unsigned stride = f.Word(stream + 36);
                if (f.Word(stream) != 0x40000002 || f.Word(stream + 8) != 2 || !stride || stride > 255) return bad("使えない種類の頂点です");
                vertices = std::min(vertices, unsigned(f.Word(stream + 20) / stride));
                if (const auto bytes = f.Follow(stream + 24); !bytes || !f.Fits(bytes, f.Word(stream + 20))) return bad("頂点の中身が足りません");
                const unsigned parts = f.Word(stream + 40);
                const auto part_list = f.Follow(stream + 44);
                if (!parts || parts > 16 || !part_list) return bad("頂点の一覧がこわれています");
                for (unsigned q = 0; q < parts; ++q)
                    if (const auto part = f.Follow(part_list + 4 * q); !part || f.Word(part) != 0x40000001 || f.Word(part + 4) > MaxUsage ||
                        (f.Word(part + 36) != 5126 && f.Word(part + 36) - 5120 > 2) || f.Word(part + 40) - 1 > 3 || f.Word(part + 48) >= stride) return bad("頂点の一覧がこわれています");
                const unsigned right = ReadVertex(f, stream).stride;
                if (!right) return bad("頂点の中の並びが半端なので使えません");
                if (stride != right) { r.uneven_stride = true; return bad("頂点の並びが半端です"); }
            }
            for (unsigned k = 0; k < sets; ++k) {
                const auto set = f.Follow(set_list + 4 * k);
                const auto primitives = set ? f.Follow(set + 16) : 0;
                const unsigned bound = set ? f.Word(set) : 0;
                if (!primitives || !f.Word(set + 12) || f.Word(set + 12) > 64 || (bound && !f.Follow(set + 4)) || bound > 32) return bad("面の一覧がこわれています");
                for (unsigned b = 0, at = unsigned(bound ? f.Follow(set + 4) : 0); b < bound; ++b)
                    if (f.Word(at + 4 * b) >= (skeletal ? bones : 1u)) return bad("骨の番号が合いません");
                for (unsigned p = 0; p < f.Word(set + 12); ++p) {
                    const auto primitive = f.Follow(primitives + 4 * p);
                    const unsigned buffers = primitive ? f.Word(primitive) : 0;
                    const auto list = primitive ? f.Follow(primitive + 4) : 0;
                    if (!buffers || buffers > 64 || !list || !f.Follow(primitive + 12)) return bad("面の一覧がこわれています");
                    for (unsigned b = 0; b < buffers; ++b) {
                        const auto buffer = f.Follow(list + 4 * b);
                        const auto indices = buffer ? f.Follow(buffer + 12) : 0;
                        const auto bytes = buffer ? f.Word(buffer + 8) : 0, format = buffer ? f.Word(buffer) : 0;
                        if (!indices || !f.Fits(indices, bytes) || (format != 5121 && format != 5123)) return bad("面の中身が足りません");
                        for (std::size_t at = 0; at + (format == 5123) < bytes; at += format == 5123 ? 2 : 1)
                            if ((format == 5123 ? f.Half(indices + at) : f.Byte(indices + at)) >= vertices) return bad("面の番号が、頂点の数を超えています");
                    }
                }
            }
        }
        for (unsigned i = 0; i < materials.count; ++i) {
            const auto material = f.Value(materials, i);
            if (!material || !f.Magic(material + 4, "MTOB") || !f.Fits(material, 0x2A0)) return bad("材質がこわれています");
            for (unsigned k = 0; k < 3; ++k) {
                const auto mapper = f.Follow(material + 628 + 4 * k);
                if (!mapper) continue;
                const auto texture = f.Follow(mapper + 8);
                if (!texture || !f.Follow(mapper + 12)) return bad("材質の画像がありません");
                if (f.Word(texture) != 0x20000004 || f.Word(texture + 28)) return bad("材質の画像の書き方が合いません");
                if (!f.Find(textures, f.Text(texture + 24))) return bad("材質の使う画像が、ファイルに入っていません");
            }
            // ゲームは共通のシェーダーを名前で探し、無ければ描く時に落ちる。
            const auto shader = f.Follow(material + 644);
            const char *shader_name = shader ? f.Text(shader + 24) : nullptr;
            if (!shader || f.Word(shader) != 0x80000001 || f.Word(shader + 28) || !shader_name || std::strcmp(shader_name, "DefaultShader") || f.Word(material + 652) || f.Word(material + 656))
                return bad("シェーダーは DefaultShader だけが使えます");
            const auto lighting = f.Follow(material + 648);
            const auto tables = lighting ? f.Follow(lighting + 40) : 0;
            // LUT を使わない材質は、項目が全部 0 の表を持つ。表そのものが無いと、ゲームは組み立てで落ちる。
            if (!tables || !f.Fits(tables, 24)) return bad("光の表（LUT）の一覧がありません");
            for (unsigned k = 0; k < 6; ++k) {
                const auto item = f.Follow(tables + 4 * k);
                const auto reference = item ? f.Follow(item + 8) : 0;
                if (!item) continue;
                if (!reference || f.Word(reference) != 0x40000000 || f.Word(reference + 12)) return bad("光の表（LUT）の書き方が合いません");
                const char *file = f.Text(reference + 4), *table = f.Text(reference + 8);
                if (!file || !table) return bad("光の表（LUT）の書き方が合いません");
                if (!n && r.stage == model_preview::Stage::Plain) r.stage = model_preview::StageOfLut(file);
                if (f.HasLut(file, table)) continue;
                const int where = shared_lut(file, table);
                if (!where) return bad("材質の使う光の表（LUT）が見つかりません");
                r.player_lut = r.player_lut || where == 2;
            }
        }
        if (!GroupsFit(f, m, materials, bone_names, meshes)) return bad("アニメの一覧が、モデルの中の材質・骨・メッシュと合いません");
        if (!n) { // ゲームが使うのは、はじめのモデル
            r.skeletal = skeletal;
            r.meshes = meshes; r.materials = materials.count; r.shapes = shapes; r.bones = bones;
        }
        r.need += Need(meshes, materials.count, shapes, bones, skeletal);
    }
    if (f.Broken()) return bad("中の番地がこわれています");
    r.posed = r.skeletal && PoseFits(f, all[9]);
    return r;
}
} // namespace gohan::game::item_model
