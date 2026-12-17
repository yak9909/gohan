"""ハッピーホームデザイナーの部品を組み直した手元の資源を、検査して SD 用の階層へ写す。"""
from pathlib import Path
import hashlib
import struct

ICON_BYTES = 4096  # 64x64 の絵 1 枚


def check_arc(data: bytes) -> str | None:
    if len(data) < 28:
        return '短すぎます'
    magic, order, _, _, size = struct.unpack_from('<4sHHII', data)
    if magic != b'darc' or order != 0xFEFF or size != len(data):
        return 'DARC ではないか、大きさが見出しと違います'
    return None


def check_icons(data: bytes) -> str | None:
    """アイコンの束: 見出し 32 B、索引（絵の番号 u16・0 u16・位置 u32）、絵。"""
    if len(data) < 32:
        return '短すぎます'
    magic, version, count, index_at, entry, start, icon = struct.unpack_from('<8s6I', data)
    if magic != b'HHDICN1\0' or version != 1 or entry != 8 or icon != ICON_BYTES or not 0 < count <= 8192:
        return 'アイコンの束の見出しが違います'
    if index_at + count * entry > start or start + count * icon > len(data):
        return 'アイコンの束の大きさが見出しと違います'
    rows = list(struct.iter_unpack('<HHI', data[index_at:index_at + count * entry]))
    if any(b[0] <= a[0] for a, b in zip(rows, rows[1:])) or any(not start <= at <= len(data) - icon for _, _, at in rows):
        return 'アイコンの束の索引が違います'
    return None


def check_items(data: bytes) -> str | None:
    """品の並び: 見出し 24 B、タブ 8 B、小分類 36 B、品 4 B。"""
    if len(data) < 24:
        return '短すぎます'
    magic, version, tabs, kinds, items, per_page, _, size = struct.unpack_from('<8s6HI', data)
    if magic != b'GOHITEM\0' or version != 1 or per_page != 15 or not tabs:
        return '品の並びの見出しが違います'
    if size != len(data) or size != 24 + 8 * tabs + 36 * kinds + 4 * items:
        return '品の並びの大きさが見出しと違います'
    return None


# 名前 → (上限のバイト, 検査)。上限は実行時に読む側と揃える。
FILES = {
    'hhd_decorate.arc': (0x10000, check_arc),
    'hhd_catalog_top.arc': (0x40000, check_arc),
    'hhd_catalog.arc': (0x100000, check_arc),
    'hhd_catalog_hang.arc': (0x100000, check_arc),
    'hhd_catalog_wall.arc': (0x100000, check_arc),
    'hhd_items.bin': (0x10000, check_items),
    'hhd_icons.bin': (0x4000000, check_icons),
    'hhd_charcreate.arc': (0x80000, check_arc),
}


def validate(name: str, data: bytes) -> None:
    limit, check = FILES[name]
    if len(data) > limit:
        raise ValueError(f'{name}: 大きすぎます（{len(data)} B）')
    if problem := check(data):
        raise ValueError(f'{name}: {problem}')


def build(source: Path, output: Path) -> list[dict]:
    """全部の検査が通ってから書く。収録しない物なので、控えにはハッシュだけを残す。"""
    blobs = {}
    for name in FILES:
        path = source / name
        if not path.is_file():
            raise ValueError(f'{path} がありません')
        blobs[name] = path.read_bytes()
        validate(name, blobs[name])
    rows = []
    output.mkdir(parents=True, exist_ok=True)
    for name, data in blobs.items():
        (output / name).write_bytes(data)
        digest = hashlib.sha256(data).hexdigest()
        rows.append({'input': name, 'input_sha256': digest, 'output': name, 'output_sha256': digest})
    return rows


def remove(output: Path) -> None:
    for name in FILES:
        (output / name).unlink(missing_ok=True)
