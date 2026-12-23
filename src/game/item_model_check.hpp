#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

// SD から読んだ bcres を、ゲームに渡す前に調べる。ゲームの組み立ては中身を疑わないので、欠けた物や足りないメモリは描画で落ちる。
// 番号はファイルの先頭からの位置。欄の値は、その欄からの相対。
namespace gohan::game::item_model {
struct Report {
    const char *problem = nullptr; // 使えない理由。nullptr なら使える
    bool skeletal = false;
    unsigned models = 0, meshes = 0, materials = 0, shapes = 0, bones = 0, material_anims = 0;
    std::uint32_t need = 0; // 組み立てに使うメモリの上限（ファイル本体は別）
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
    // 相対をたどる。0 か、ファイルの外なら 0。
    std::size_t Follow(std::size_t at) const {
        const auto step = static_cast<std::int32_t>(Word(at));
        if (!step) return 0;
        const auto to = static_cast<long long>(at) + step;
        return to > 0 && Fits(static_cast<std::size_t>(to), 4) ? static_cast<std::size_t>(to) : 0;
    }
    const char *Text(std::size_t at) const { // 終わりの 0 まで中にある時だけ
        const auto start = Follow(at);
        return start && std::memchr(data_ + start, 0, size_ - start) ? reinterpret_cast<const char *>(data_ + start) : nullptr;
    }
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
    std::size_t Find(const Dictionary &d, const char *name) const {
        if (d.ok && name) for (unsigned i = 0; i < d.count; ++i) if (const char *n = Name(d, i); n && !std::strcmp(n, name)) return Value(d, i);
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
};
constexpr unsigned MaxMeshes = 16, MaxMaterials = 8, MaxBones = 32;

// 組み立てに使う量。元のモデル 778 本を組み立てて測った値を、どれも上回るように決めた。
constexpr std::uint32_t Need(unsigned meshes, unsigned materials, unsigned shapes, unsigned bones, bool skeletal) {
    return 2600 + 420 * shapes + 200 * meshes + 620 * materials + 280 * bones + (skeletal ? 900 : 0);
}

// shared_lut(ファイル名, 表の名前): ゲームが共有で読んでいる LUT にあるか。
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
        if (skeletal) {
            const auto skeleton = f.Follow(m + 224);
            const auto dict = skeleton ? f.Dict(skeleton + 24) : Cgfx::Dictionary{};
            if (!skeleton || !dict.ok || !dict.count) return bad("骨がありません");
            if (dict.count > MaxBones) return bad("骨は32本までです");
            bones = dict.count;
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
                        if (!indices || !f.Fits(indices, f.Word(buffer + 8))) return bad("面の中身が足りません");
                    }
                }
            }
            for (unsigned k = 0; k < streams; ++k) {
                const auto stream = f.Follow(stream_list + 4 * k);
                if (!stream) return bad("頂点の一覧がこわれています");
                if (f.Word(stream) != 0x40000002) continue; // 全部の頂点で同じ値の物は、中身を持たない
                if (const auto bytes = f.Follow(stream + 24); !bytes || !f.Fits(bytes, f.Word(stream + 20))) return bad("頂点の中身が足りません");
            }
        }
        for (unsigned i = 0; i < materials.count; ++i) {
            const auto material = f.Value(materials, i);
            if (!material || !f.Magic(material + 4, "MTOB") || !f.Fits(material, 0x2A0)) return bad("材質がこわれています");
            for (unsigned k = 0; k < 3; ++k) {
                const auto mapper = f.Follow(material + 628 + 4 * k);
                if (!mapper) continue;
                const auto texture = f.Follow(mapper + 8);
                if (!texture) return bad("材質の画像がありません");
                if (f.Word(texture) == 0x20000004 && !f.Find(textures, f.Text(texture + 24))) return bad("材質の使う画像が、ファイルに入っていません");
            }
            const auto lighting = f.Follow(material + 648);
            const auto tables = lighting ? f.Follow(lighting + 40) : 0;
            for (unsigned k = 0; tables && k < 6; ++k) {
                const auto item = f.Follow(tables + 4 * k);
                const auto reference = item ? f.Follow(item + 8) : 0;
                if (!reference || f.Word(reference) != 0x40000000) continue;
                const char *file = f.Text(reference + 4), *table = f.Text(reference + 8);
                if (!file || !table || (!f.HasLut(file, table) && !shared_lut(file, table))) return bad("材質の使う光の表（LUT）が見つかりません");
            }
        }
        if (!n) { // ゲームが使うのは、はじめのモデル
            r.skeletal = skeletal;
            r.meshes = meshes; r.materials = materials.count; r.shapes = shapes; r.bones = bones;
        }
        r.need += Need(meshes, materials.count, shapes, bones, skeletal);
    }
    return r;
}
} // namespace gohan::game::item_model
