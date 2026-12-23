#!/usr/bin/env python3
"""文言の字が、ゲームの書体にあるかを手元の ROM の展開物で確かめ、あった字だけを tools/game_glyphs.txt に書く。

書体に無い字は、実機で「？」の字形になる。一覧はこの道具だけが書き、check.py は一覧に無い字を使う文言を断る。
書体は引数か、gohan.local.toml の [rom] acnl_update_romfs の中の Font/Garden_msg_size16.bcfnt を読む。
"""
from __future__ import annotations

import argparse
from pathlib import Path
import struct
import sys
import tomllib

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
FONT = 'Font/Garden_msg_size16.bcfnt'
HEADER = '# ゲームの書体に字形があると確かめた字。手で足さず、python tools/game_glyphs.py で作り直す。\n'


def font_characters(data: bytes) -> set[str]:
    """書体の CMAP にある字。"""
    if data[:4] != b'CFNT' or len(data) < 20:
        raise ValueError('書体のファイル（CFNT）ではありません')
    offset, = struct.unpack_from('<H', data, 6)
    blocks, = struct.unpack_from('<I', data, 16)
    found: set[str] = set()
    for _ in range(blocks):
        kind, size = struct.unpack_from('<4sI', data, offset)
        if size < 8 or offset + size > len(data):
            raise ValueError('書体の区画の大きさが不正です')
        if kind == b'CMAP':
            first, last, method = struct.unpack_from('<HHH', data, offset + 8)
            table = offset + 20
            if method == 0:
                found.update(map(chr, range(first, last + 1)))
            elif method == 1:
                found.update(chr(c) for c in range(first, last + 1)
                             if struct.unpack_from('<H', data, table + 2 * (c - first))[0] != 0xFFFF)
            elif method == 2:
                count, = struct.unpack_from('<H', data, table)
                pairs = (struct.unpack_from('<HH', data, table + 2 + 4 * i) for i in range(count))
                found.update(chr(c) for c, glyph in pairs if glyph != 0xFFFF)
            else:
                raise ValueError('書体の字の表の形式が不明です')
        offset += size
    if not found:
        raise ValueError('書体に字の表がありません')
    return found


def used(root: Path, allow: list[dict]) -> dict[str, list[str]]:
    """文言の字と、使っている所。check.py と同じ取り出し方・同じ例外にする。"""
    places: dict[str, list[str]] = {}
    files = [*sorted((root / 'src').rglob('*')), *sorted((root / 'spec').glob('*'))]
    for file in files:
        name = file.relative_to(root).as_posix()
        if not file.is_file() or any(e['path'] == name and e['rule'] == 'glyph' and 'line' not in e for e in allow):
            continue
        for line, text in check.game_texts(name, file.read_text(encoding='utf-8-sig')):
            for char in {c for c in text if ord(c) > 0x7E}:
                places.setdefault(char, []).append(f'{name}:{line}')
    return places


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--font', type=Path, help='Garden_msg_size16.bcfnt（省略時は gohan.local.toml から探す）')
    parser.add_argument('--root', type=Path, default=ROOT)
    parser.add_argument('text', nargs='*', help='この文字列の字だけを調べる（一覧は書かない）')
    args = parser.parse_args(argv)
    try:
        font = args.font
        if font is None:
            local = args.root / 'gohan.local.toml'
            rom = tomllib.loads(local.read_text(encoding='utf-8-sig')).get('rom', {}) if local.exists() else {}
            if not rom.get('acnl_update_romfs'):
                raise ValueError('--font か、gohan.local.toml の [rom] acnl_update_romfs が必要です')
            font = args.root / rom['acnl_update_romfs'] / FONT
        have = font_characters(font.read_bytes())
        if args.text:
            missing = sorted({c for c in ''.join(args.text) if c not in have})
            print('書体に無い字: ' + ''.join(missing) if missing else '全部の字が書体にあります')
            return 1 if missing else 0
        allow_file = args.root / 'tools/check_allow.toml'
        places = used(args.root, check.load_allow(allow_file.read_bytes()) if allow_file.exists() else [])
    except (OSError, ValueError, struct.error) as error:
        print(f'game_glyphs: エラー: {error}', file=sys.stderr)
        return 2
    missing = sorted(c for c in places if c not in have)
    for char in missing:
        print(f'書体に無い字: {char}（U+{ord(char):04X}） {"、".join(sorted(set(places[char])))}')
    if missing:
        return 1  # 1 字でも無ければ、一覧を書き換えない
    chars = ''.join(sorted(places))
    lines = [chars[i:i + 64] for i in range(0, len(chars), 64)]
    (args.root / check.GLYPHS).write_bytes((HEADER + '\n'.join(lines) + '\n').encode('utf-8'))
    print(f'{check.GLYPHS}: {len(chars)} 字')
    return 0


if __name__ == '__main__':
    sys.exit(main())