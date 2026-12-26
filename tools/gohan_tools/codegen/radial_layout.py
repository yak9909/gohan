#!/usr/bin/env python3
"""ラジアルメニューの上画面のレイアウトと絵を作る。絵は全部自作。"""
from __future__ import annotations

import argparse
import math
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import terrain_layout as base  # noqa: E402
from radial_icons import ICONS  # noqa: E402

CENTRE = (200, 120)
RADIUS = 42               # 真ん中から、ボタンの中心まで
BACK, BUTTON, RIM, GLOW = 75, 22, 24, 26.5  # 丸の半径: 後ろの影、ボタンの地、いつものふち、選んだ時のふち
ICON = 28
SHADE, SHADE_ALPHA = (40, 24, 12, 255), 45
CREAM, YELLOW = (255, 250, 226, 255), (255, 214, 40, 255)
STRIPE = .13  # 縞の明るい所を、地の色からどれだけ白へ寄せるか
TEXT_Y, TEXT_SIZE, INK = 209, 20, (107, 63, 18, 255)  # 選んだ物の名前。丸の下
EDGES = ((-1, -1), (1, -1), (-1, 1), (1, 1), (0, 2))     # 背景に関わらず読めるように、明るいふちを付ける
CROSS = 9.5  # クロスヘアーの輪の半径
# 上から時計回り。色は、下画面のメニューのタブと同じ調子
SLOTS = (('works', '公共事業', (240, 128, 64)), ('map', 'マップ', (50, 145, 215)),
         ('terrain', '地形', (24, 158, 152)), ('grass', 'しばふ', (122, 184, 52)))
QUARTER = 32


def quarter() -> bytes:
    """丸の左上の 4 分の 1。4 枚を裏返して並べ、どの大きさの丸にも使う。"""
    out = []
    for y in range(QUARTER):
        for x in range(QUARTER):
            count = sum((QUARTER - x - (sx + .5) / 4) ** 2 + (QUARTER - y - (sy + .5) / 4) ** 2 <= (QUARTER - .5) ** 2 for sx in range(4) for sy in range(4))
            out.append((255, 255, 255, count * 255 // 16))
    return base.bclim(QUARTER, out)


def stripe() -> bytes:
    """縞の 1 周期（8 画素角）。ゲームのタブの縞と同じく、45 度に回して繰り返す。"""
    return base.bclim(8, [(c, c, c, 255) for y in range(8) for c in (0 if y < 4 else 255,) * 8])


def ring() -> bytes:
    """クロスヘアーの輪の左上の 4 分の 1（16 画素角）。白い輪の内と外に、白い所でも見えるように濃いふちを付ける。"""
    size, scale, out = 16, 16 / CROSS, []
    for y in range(size):
        for x in range(size):
            hits = []
            for k in range(16):
                r = math.hypot(size - x - (k % 4 + .5) / 4, size - y - (k // 4 + .5) / 4) / scale
                if CROSS - 5.5 <= r <= CROSS:
                    hits.append(base.WHITE4 if CROSS - 4.3 <= r <= CROSS - 1.2 else SHADE)
            n = len(hits)
            out.append((*(sum(c[i] for c in hits) // n if n else 0 for i in range(3)), n * 255 // 16))
    return base.bclim(size, out)


def icon(name: str) -> bytes:
    return base.bclim(32, [(255, 255, 255, int(c, 16) * 17) for row in ICONS[name] for c in row])


def disc(a: base.Layout, name: str, x: float, y: float, r: float, colour, alpha: int = 255, light=None, texture: str = 'own_arc.bclim') -> None:
    """light: 縞の明るい所の色。無ければ、colour の 1 色。"""
    for i, (dx, dy, uv) in enumerate(((-r, -r, (0, 0, 1, 1)), (0, -r, (1, 0, 0, 1)), (-r, 0, (0, 1, 1, 0)), (0, 0, (1, 1, 0, 0)))):
        if light:
            a.pic(f'{name}{i}', x + dx, y + dy, r, r, texture, uv, white=light, black=(*colour[:3], 0), vertex=(colour,) * 4, stripe='own_stripe.bclim')
        else:
            a.pic(f'{name}{i}', x + dx, y + dy, r, r, texture, uv, white=colour, alpha=alpha)


def place(index: int) -> tuple[float, float]:
    angle = 2 * math.pi * index / len(SLOTS)
    return CENTRE[0] + RADIUS * math.sin(angle), CENTRE[1] - RADIUS * math.cos(angle)


def layout() -> bytes:
    a = base.Layout(400)
    a.group('N_All', *CENTRE)
    disc(a, 'back', *CENTRE, BACK, SHADE, SHADE_ALPHA)
    for i, (name, _, colour) in enumerate(SLOTS):
        x, y = place(i)
        a.group(f'N{i}', x, y)
        a.group(f'G{i}', x, y, shown=False)
        disc(a, f'g{i}', x, y, GLOW, YELLOW)
        a.end()
        disc(a, f'r{i}', x, y, RIM, CREAM)
        disc(a, f'b{i}', x, y, BUTTON, (*colour, 255), light=(*(int(c + (255 - c) * STRIPE) for c in colour), 255))
        a.pic(f'i{i}', x - ICON / 2, y - ICON / 2, ICON, ICON, f'own_{name}.bclim')
        a.end()
    a.group('Cross', *CENTRE)
    disc(a, 'c', *CENTRE, CROSS, base.WHITE4, texture='own_cross.bclim')
    a.end()
    a.end()
    for i, (_, label, _) in enumerate(SLOTS):
        a.group(f'L{i}', CENTRE[0], TEXT_Y, shown=False)
        for k, (dx, dy) in enumerate(EDGES):
            a.text(f'e{i}{k}', CENTRE[0] + dx, TEXT_Y + dy, 300, TEXT_SIZE, label, TEXT_SIZE, CREAM)
        a.text(f't{i}', CENTRE[0], TEXT_Y, 300, TEXT_SIZE, label, TEXT_SIZE, INK)
        a.end()
    return a.build()


def images() -> dict[str, bytes]:
    return {'own_arc.bclim': quarter(), 'own_stripe.bclim': stripe(), 'own_cross.bclim': ring(), **{f'own_{name}.bclim': icon(name) for name, _, _ in SLOTS}}


def header() -> str:
    pictures = images()
    out = '// radial_layout.py が作る。編集しない。\n#pragma once\nnamespace gohan::game::radial_layout {\n'
    out += f'inline constexpr int Slots = {len(SLOTS)}, Button = {BUTTON}, Radius = {RADIUS}, ShadeAlpha = {SHADE_ALPHA};\n' + base.array('Data', layout())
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
