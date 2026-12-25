#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

// どのアイテムに SD のどのモデルを使うか。SD に残す形は、1 行に「番号（16 進 4 桁） ファイルの名前」。PC で試験する。
namespace gohan::features::item_model {
struct Assignment {
    std::uint16_t id = 0;
    std::string file;
    bool operator==(const Assignment &) const = default;
};
class Assignments {
  public:
    static constexpr std::size_t Max = 32, MaxName = 96;
    static constexpr std::uint16_t First = 0x2000, Last = 0x372A;
    static bool ValidId(long id) { return id >= First && id <= Last; }
    // 「models」の中のファイルか、その中のフォルダ 1 つ下のファイル（フォルダ/名前.bcres）。外へ出る物と、行を壊す物は使わない。
    static bool ValidFile(std::string_view name) {
        if (name.size() > MaxName || name.find_first_of("\\:") != name.npos) return false;
        for (const char c : name) if (static_cast<unsigned char>(c) < 0x20) return false;
        if (const auto slash = name.find('/'); slash != name.npos) {
            if (!slash || name.front() == '.') return false;
            name.remove_prefix(slash + 1);
        }
        if (name.size() <= 6 || name.find('/') != name.npos) return false;
        constexpr std::string_view extension = ".bcres";
        const auto tail = name.substr(name.size() - extension.size());
        return std::equal(tail.begin(), tail.end(), extension.begin(), [](char a, char b) { return (a >= 'A' && a <= 'Z' ? a + 32 : a) == b; });
    }
    // 一覧に出す名前。フォルダと「.bcres」は出さない。
    static std::string Shown(std::string_view file) {
        if (const auto slash = file.find('/'); slash != file.npos) file.remove_prefix(slash + 1);
        return std::string(file.substr(0, file.size() - 6));
    }
    // 一覧に出す物。own は、選ぶアイテムのモデルの名前のフォルダの中身で、先に並べる。common は「models」の直下。
    static std::vector<std::string> Choices(std::string_view model, std::vector<std::string> own, std::vector<std::string> common, std::size_t max) {
        for (auto &name : own) name = std::string(model) + "/" + name;
        std::sort(own.begin(), own.end());
        std::sort(common.begin(), common.end());
        own.insert(own.end(), common.begin(), common.end());
        std::erase_if(own, [](const std::string &name) { return !ValidFile(name); });
        if (own.size() > max) own.resize(max);
        return own;
    }
    const std::vector<Assignment> &All() const { return list_; }
    const std::string *Find(std::uint16_t id) const {
        const auto at = At(id);
        return at == list_.end() ? nullptr : &at->file;
    }
    // 同じ番号があれば入れ替える。満杯か、使えない番号・名前なら false で、何も変えない。
    bool Set(std::uint16_t id, std::string_view file) {
        if (!ValidId(id) || !ValidFile(file)) return false;
        const auto at = At(id);
        if (at != list_.end()) { list_[std::size_t(at - list_.begin())].file = file; return true; }
        if (list_.size() >= Max) return false;
        list_.push_back({id, std::string(file)});
        return true;
    }
    bool Remove(std::uint16_t id) {
        const auto at = At(id);
        if (at == list_.end()) return false;
        list_.erase(at);
        return true;
    }
    std::string Text() const {
        std::string out;
        for (const auto &a : list_) {
            char id[8];
            std::snprintf(id, sizeof(id), "%04X ", unsigned(a.id));
            out += id + a.file + "\n";
        }
        return out;
    }
    // 読めない行は飛ばす。
    static Assignments Parse(std::string_view text) {
        Assignments out;
        while (!text.empty()) {
            const auto end = std::min(text.find('\n'), text.size());
            auto line = text.substr(0, end);
            text.remove_prefix(std::min(end + 1, text.size()));
            if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
            if (line.size() < 6 || line[4] != ' ') continue;
            unsigned id = 0;
            bool ok = true;
            for (unsigned i = 0; i < 4; ++i) {
                const char c = line[i];
                const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
                ok = ok && digit >= 0;
                id = id * 16 + unsigned(digit < 0 ? 0 : digit);
            }
            if (ok) out.Set(std::uint16_t(id), line.substr(5));
        }
        return out;
    }

  private:
    std::vector<Assignment>::const_iterator At(std::uint16_t id) const {
        return std::find_if(list_.begin(), list_.end(), [id](const Assignment &a) { return a.id == id; });
    }
    std::vector<Assignment> list_;
};
} // namespace gohan::features::item_model
