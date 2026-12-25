#!/usr/bin/env python3
"""モデルを選ぶカタログに重ねる物（「まわす」のタブと暗幕、上画面の左下の文字）のレイアウトを作る。

タブの形・縞・ふちは地形エディターと同じ部品。ゲームの絵は名前で指すだけで、中身は入れない。
"""
from __future__ import annotations

import argparse
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import terrain_layout as base  # noqa: E402

DIM = 110  # 暗幕の濃さ
# 左下の文字: スタイル変更の画面の左下と同じ大きさ・色・左の余白。カタログの名札（右下）をよけて、その上に置く。
TEXT_X, TEXT_W, TEXT_SIZE, ROOM = 8, 384, 24, 32
LINES = (180, 204)  # 2 行の中心の高さ。1 行の時は下を使う
INK, EDGE = (141, 56, 0, 255), (255, 250, 226, 255)
RIM = ((-1, -1), (1, -1), (-1, 1), (1, 1), (0, 2))  # 背景の色に関わらず読めるように、明るいふちを付ける


def tab_layout() -> bytes:
    a = base.Layout()
    a.pic('Dim', 0, 0, 320, 240, 'own_white.bclim', white=(0, 0, 0, 255), alpha=0)
    a.group('N_Tabs', 160, 0)
    base.tab(a, 0, 'まわす', 1)
    a.end()
    return a.build()


def text_layout() -> bytes:
    a = base.Layout(400)
    for line, y in enumerate(LINES):
        a.group(f'N{line}', 200, y, shown=False)
        for i, (dx, dy) in enumerate(RIM):
            a.text(f'r{line}{i}', TEXT_X + TEXT_W / 2 + dx, y + dy, TEXT_W, TEXT_SIZE, '', TEXT_SIZE, EDGE, room=ROOM, left=True)
        a.text(f't{line}', TEXT_X + TEXT_W / 2, y, TEXT_W, TEXT_SIZE, '', TEXT_SIZE, INK, room=ROOM, left=True)
        a.end()
    return a.build()


def images() -> dict[str, bytes]:
    pictures = base.images()
    return {name: pictures[name] for name in ('own_white.bclim', 'own_rim.bclim')}


def header() -> str:
    pictures = images()
    out = '// turn_layout.py が作る。編集しない。\n#pragma once\nnamespace gohan::game::turn_layout {\n'
    for name, value in (('TabX', base.TAB_X), ('TabW', base.TAB_W), ('TabH', base.TAB_H), ('DimAlpha', DIM), ('Lines', len(LINES)), ('Rims', len(RIM)),
                        ('TextWidth', TEXT_W), ('TextRoom', ROOM)):
        out += f'inline constexpr int {name} = {value};\n'
    out += base.array('TabData', tab_layout()) + base.array('TextData', text_layout())
    for i, data in enumerate(pictures.values()):
        out += base.array(f'Image{i}', data)
    out += 'struct Own { const char *name; const unsigned char *data; unsigned bytes; };\ninline constexpr Own Images[] = {'
    return out + ', '.join(f'{{"{name}", Image{i}, sizeof(Image{i})}}' for i, name in enumerate(pictures)) + '};\n}\n'


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True)
    base.write(parser.parse_args().out, header())


if __name__ == '__main__':
    main()
