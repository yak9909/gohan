#!/usr/bin/env python3
"""しばふエディターの下画面のレイアウトと、自作の小さな絵を作る。ゲームの絵は名前で指すだけで、中身は入れない。座標は下画面の画素（左上が 0, 0）。"""
from __future__ import annotations

import argparse
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import terrain_layout as base  # noqa: E402

NEAR, WHITE4 = base.NEAR, base.WHITE4
MAP_X, MAP_Y, MAP_W, MAP_H = 7, 7, 224, 192
MARKS, LINES, BRUSH = 32, 8, 128  # 建物の印の数、区画の境目の線の数（縦・横それぞれ）、ブラシの枠の絵の大きさ
BAR_X, BAR_Y, BAR_HALF, BAR_TRAVEL = 207, 223, 80, 66  # 不透明度の棒: 中心、溝の半分、つまみの中心が動く幅（±）
GRASS, CREAM = (115, 189, 74), (255, 255, 200)
INK, WOOD, PAPER, SHADE = (107, 63, 18, 255), (166, 104, 40, 255), (255, 253, 240, 255), (80, 40, 0, 255)
# 触れる部品: 名前、見える所（x, y, 幅, 高さ）。並びは C++ 側の Part と同じ。
BUTTONS = (('un', 240, 3, 77, 28), ('gr', 240, 38, 36, 34), ('er', 281, 38, 36, 34), ('kd', 240, 91, 25, 24), ('ku', 292, 91, 25, 24),
           ('ok', 240, 140, 77, 28), ('cl', 240, 175, 77, 28), ('ho', 204, 11, 23, 23), ('zo', 177, 172, 23, 23), ('zi', 204, 172, 23, 23))
RECT = {name: rect for name, *rect in BUTTONS}
FLAT, ROUND, BOX = 'own_white.bclim', 'own_round.bclim', 'own_box.bclim'


def slab(a: base.Layout, name: str, x: float, y: float, w: float, h: float, white, black, alpha: int, corner: int) -> None:
    """編集画面のボタンの絵（64 画素角。見える所は 12〜52）を、角を伸ばさずに広げる。"""
    xs, ys, us = (0, corner, w - corner, w), (0, corner, h - corner, h), (12, 24, 40, 52)
    for j in range(3):
        for i in range(3):
            a.pic(f'{name}{j}{i}', x + xs[i], y + ys[j], xs[i + 1] - xs[i], ys[j + 1] - ys[j], 'my_edt_btn_00.bclim',
                  (us[i] / 64, us[j] / 64, us[i + 1] / 64, us[j + 1] / 64), white=white, black=black, alpha=alpha)


def dark(a: base.Layout, name: str, icon: str, size: int, dx: float = 0, dy: float = 0, white=(255, 255, 255), black=CREAM, corner: int = 12, rect=None,
         text: str = '', centre: float | None = None, size_text: float = 17) -> None:
    """rect が無ければ、この画面のボタンの場所。text があれば、絵は左から centre の所、字は右に置く。"""
    x, y, w, h = rect or RECT[name]
    slab(a, name + 's', x + 2, y + 3, w, h, SHADE, (*SHADE[:3], 0), 60, corner)
    a.group(name, x + w / 2, y + h / 2)
    slab(a, name + 'b', x, y, w, h, (115, 75, 75, 255), (55, 0, 35, 0), 255, corner)
    a.pic(name + 'i', x + (w / 2 if centre is None else centre) - size / 2 + dx, y + (h - size) / 2 + dy, size, size, icon, white=(*white, 255), black=(*black, 0))
    if text:
        a.text(name + 't', x + 57, y + h / 2 - 1, 80, 20, text, size_text, (255, 252, 225, 255))
    a.end()


def field(a: base.Layout, name: str, x: float, y: float, w: float, h: float, text: str, size: float = 16) -> None:
    a.nine(name + 'O', x, y, w, h, BOX, 16, 5, WOOD)
    a.nine(name + 'I', x + 1, y + 1, w - 2, h - 2, BOX, 16, 5, PAPER)
    a.text(name + 'T', x + w / 2, y + h / 2 - 1, w + 12, 18, text, size, INK, room=8)


def key(a: base.Layout, name: str, sign: str, rect=None, size: float = 18) -> None:
    x, y, w, h = rect or RECT[name]
    a.pic(name + 's', x + 1, y + 2, w, h, FLAT, white=SHADE, alpha=60)
    a.group(name, x + w / 2, y + h / 2)
    light, deep = (250, 200, 120, 255), (215, 153, 80, 255)  # ゲームのキーの色
    a.pic(name + 'b', x, y, w, h, 'KtpQweKey00.bclim', white=WHITE4, black=(115, 80, 25, 0), vertex=(light, light, deep, deep))
    a.text(name + 't', x + w / 2, y + h / 2 - 1, 24, 20, sign, size, (90, 30, 0, 255))
    a.end()


def common(a: base.Layout, name: str, text: str, rect=None) -> None:
    """ゲームの共通のボタン。縞が 16 画素の繰り返しなので、真ん中の 32 画素を抜いて 116 → 84 画素にし、列の幅に合わせる。色は C++ が入れる。"""
    x, y, w, h = rect or RECT[name]
    half, left = 48 * w / 84, x - 6 * w / 84
    sides = (('L', left, (0, 0, 48 / 128, 1)), ('R', left + half, (80 / 128, 0, 1, 1)))
    for side, at, uv in sides:
        a.pic(name + 's' + side, at + 1, y, half, 32, 'my_cbn_btn.bclim', uv, white=(0, 48, 63, 255), black=(0, 48, 63, 0), alpha=60)
    a.group(name, x + w / 2, y + h / 2)
    for side, at, uv in sides:
        a.pic(name + 'b' + side, at, y - 2, half, 32, 'my_cbn_btn.bclim', uv, white=(235, 255, 255, 255), black=(0, 200, 195, 0))
    a.text(name + 'S', x + w / 2 + 1, y + 15, 80, 22, text, 19, (215, 255, 255, 255))
    a.text(name + 'T', x + w / 2, y + 14, 80, 22, text, 19, (105, 45, 20, 255), (35, 10, 0, 255))
    a.end()


def main_layout() -> bytes:
    a = base.Layout()
    cream = (255, 240, 190, 255)
    a.pic('Back', -56, 0, 432, 240, 'my_mvm_check.bclim', (0, 0, 6.75, 3.75), wrap=1, vertex=(WHITE4, WHITE4, cream, cream))
    a.group('N_Map', MAP_X + MAP_W / 2, MAP_Y + MAP_H / 2)
    a.pic('MapSh', 6, 6, 232, 200, FLAT, white=SHADE, alpha=70)
    for i, (n, colour) in enumerate(((0, WOOD), (1, (240, 178, 98, 255)), (3, (140, 84, 30, 255)))):
        a.pic(f'MapF{i}', 3 + n, 3 + n, 232 - 2 * n, 200 - 2 * n, FLAT, white=colour)
    area = (MAP_X, MAP_Y, MAP_W, MAP_H)
    # Town・TownN・Cells・Brush の絵は、組んだ後に C++ がメモリから直接貼る（白い絵は仮）
    a.pic('Town', *area, FLAT)
    a.pic('TownN', *area, FLAT, wrap=NEAR, shown=False)
    a.pic('Cells', *area, FLAT, wrap=NEAR, white=(*GRASS, 255), black=(*GRASS, 0))
    a.pic('Grid', *area, 'own_grid.bclim', (0, 0, MAP_W / 8, MAP_H / 8), wrap=1 | NEAR, alpha=60, shown=False)
    for i in range(LINES):
        a.pic(f'v{i}', MAP_X, MAP_Y, 1, MAP_H, FLAT, shown=False)
        a.pic(f'w{i}', MAP_X, MAP_Y, MAP_W, 1, FLAT, shown=False)
    for i in range(MARKS):
        a.pic(f'h{i:02d}', MAP_X, MAP_Y, 16, 16, 'tc_mpi_A_00.bclim', shown=False)
    a.pic('Me', MAP_X, MAP_Y, 16, 16, 'tc_mpi_A_00.bclim', (.5, .5, .75, .75), shown=False)
    a.pic('Brush', MAP_X, MAP_Y, BRUSH, BRUSH, FLAT, wrap=NEAR, shown=False)
    dark(a, 'ho', 'own_house.bclim', 20, corner=7)
    dark(a, 'zo', 'my_pct_zoomD.bclim', 20, corner=7)
    dark(a, 'zi', 'my_pct_zoomU.bclim', 20, corner=7)
    field(a, 'zm', 149, 175, 24, 17, '×1', 13)
    a.end()
    a.group('N_Tool', 278.5, 103)
    dark(a, 'un', 'my_edt_undo.bclim', 26, dx=1.5, dy=.5)
    dark(a, 'gr', 'my_edt_Ipen_01.bclim', 28, white=CREAM, black=(62, 136, 34))
    dark(a, 'er', 'own_eraser.bclim', 32)
    a.text('SizeT', 278.5, 82, 80, 14, 'ブラシサイズ', 13, INK)
    key(a, 'kd', 'ー')
    key(a, 'ku', '＋')
    field(a, 'sz', 267, 91, 23, 24, '1')
    common(a, 'ok', 'けってい')
    common(a, 'cl', 'とじる')
    a.end()
    a.group('N_Foot', 160, 223)
    a.nine('FO', 3, 209, 314, 28, ROUND, 32, 12, (224, 150, 40, 255))
    a.nine('FI', 5, 211, 310, 24, ROUND, 32, 11, (255, 250, 226, 255))
    a.text('OpT', 32, 222, 64, 18, '不透明度', 14, INK)
    field(a, 'op', 58, 213, 40, 20, '100%')
    a.end()
    return a.build()


# ---- 自作の絵 ----
def inside(polygon, x: float, y: float) -> bool:
    hit = False
    for (x0, y0), (x1, y1) in zip(polygon, (*polygon[1:], polygon[0])):
        if (y0 > y) != (y1 > y) and x < x0 + (y - y0) * (x1 - x0) / (y1 - y0):
            hit = not hit
    return hit


def shape(adds, cuts=()) -> bytes:
    """32 画素角の塗りの絵。色は 0 にして、部品の色（クリーム）で塗らせる。1 画素を 8×8 に分けてならす。"""
    pixels = []
    for y in range(32):
        for x in range(32):
            count = 0
            for k in range(64):
                at = (x + (k % 8 + .5) / 8, y + (k // 8 + .5) / 8)
                count += any(inside(p, *at) for p in adds) and not any(inside(p, *at) for p in cuts)
            pixels.append((0, 0, 0, count * 255 // 64))
    return base.bclim(32, pixels)


def images() -> dict[str, bytes]:
    bar = ((7, 23.6), (25, 23.6), (26, 24.8), (25, 26), (7, 26), (6, 24.8))
    line = (255, 255, 255, 255)
    return {
        'own_white.bclim': base.bclim(8, [WHITE4] * 64),
        'own_round.bclim': base.bclim(32, base.paint(32, ((0, 11, (255, 255, 255)),))),
        'own_box.bclim': base.bclim(16, base.paint(16, ((0, 4, (255, 255, 255)),))),
        'own_grid.bclim': base.bclim(8, [line if x == 0 or y == 0 else (255, 255, 255, 0) for y in range(8) for x in range(8)]),
        'own_eraser.bclim': shape((((17.5, 6.5), (26, 13), (17.5, 24.5), (9, 18)), bar), (((13.4, 11.9), (22.2, 18.5), (21.4, 19.5), (12.6, 12.9)),)),
        'own_house.bclim': shape((((16, 5.5), (27, 15.5), (24.6, 17.6), (16, 9.8), (7.4, 17.6), (5, 15.5)), ((16, 12), (23, 18.2), (23, 26), (9, 26), (9, 18.2))),
                                 (((14, 19.5), (18, 19.5), (18, 26.1), (14, 26.1)),)),
    }


def header() -> str:
    out = '// grass_layout.py が作る。編集しない。\n#pragma once\nnamespace gohan::game::grass::layout {\n'
    out += ''.join(f'inline constexpr int {k} = {v};\n' for k, v in (
        ('MapX', MAP_X), ('MapY', MAP_Y), ('MapW', MAP_W), ('MapH', MAP_H), ('Marks', MARKS), ('Lines', LINES), ('Brush', BRUSH),
        ('BarX', BAR_X), ('BarY', BAR_Y), ('BarHalf', BAR_HALF), ('BarTravel', BAR_TRAVEL)))
    out += 'struct Button { const char *name; short x, y, w, h; };\ninline constexpr Button Buttons[] = {'
    out += ', '.join('{"%s", %d, %d, %d, %d}' % b for b in BUTTONS) + '};\n'
    out += base.array('Main', main_layout())
    pictures = images()
    for i, data in enumerate(pictures.values()):
        out += base.array(f'Image{i}', data)
    out += 'struct Own { const char *name; const unsigned char *data; unsigned bytes; };\ninline constexpr Own Images[] = {'
    out += ', '.join(f'{{"{name}", Image{i}, sizeof(Image{i})}}' for i, name in enumerate(pictures)) + '};\n}\n'
    return out


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True)
    base.write(parser.parse_args().out, header())


if __name__ == '__main__':
    main()
