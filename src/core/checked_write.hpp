#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>

namespace gohan::core::files {
// 途中で電源が切れても、前の中身か新しい中身のどちらかが残る書き方。
// 「.tmp」へ書いて読み直し、前の物を「.old」へ移してから名前を替え、もう一度読み直す。失敗したら前の物へ戻す。
// Files: Exists・Rename・Remove・Write・Same（中身が一致するか）。段ごとの失敗を試せるよう、操作は渡してもらう。
// 前の回が名前を替える途中で止まっていたら、前の物を戻す。読む前にも呼ぶ。戻せなければ false。
template <class Files> bool RecoverPrevious(const char *path, Files &files) {
    char old[256];
    const int n = std::snprintf(old, sizeof(old), "%s.old", path);
    if (n <= 0 || std::size_t(n) >= sizeof(old)) return false;
    return files.Exists(path) || !files.Exists(old) || files.Rename(old, path);
}
template <class Files> bool CheckedWrite(const char *path, std::span<const std::uint8_t> data, Files &files) {
    char fresh[256], old[256];
    const int a = std::snprintf(fresh, sizeof(fresh), "%s.tmp", path), b = std::snprintf(old, sizeof(old), "%s.old", path);
    if (a <= 0 || b <= 0 || std::size_t(a) >= sizeof(fresh) || std::size_t(b) >= sizeof(old)) return false;
    if (!RecoverPrevious(path, files)) return false;
    if (!files.Write(fresh, data)) return false;
    if (!files.Same(fresh, data)) {
        files.Remove(fresh);
        return false;
    }
    const bool had = files.Exists(path);
    if (files.Exists(old) && !files.Remove(old)) return false;
    if (had && !files.Rename(path, old)) return false;
    if (files.Rename(fresh, path)) {
        if (files.Same(path, data)) return true;
        files.Remove(path);
    }
    if (had) files.Rename(old, path);
    return false;
}
} // namespace gohan::core::files
