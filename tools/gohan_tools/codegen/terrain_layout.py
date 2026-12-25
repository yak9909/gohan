#!/usr/bin/env python3
"""地形エディターの下画面のレイアウトと、自作の小さな絵を作る。ゲームの絵は名前で指すだけで、中身は入れない。

座標は下画面の画素（左上が 0, 0）で書き、レイアウトの座標（中心が 0, 0、上が正）へ直す。
"""
from __future__ import annotations

import argparse
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import terrain_arrows  # noqa: E402

SCREEN_W, SCREEN_H = 320, 240
# C++ 側と同じ値を使う所。Pos はヘッダーへ書き出す。
MAP_X, MAP_Y, CELL, ACRE = 7, 31, 28, 27
LIST_X, LIST_Y, LIST_DX, LIST_DY, LIST_PIC = 222, 37, 36, 40, 33
TAB_X, TAB_DX, TAB_W, TAB_H = 2, 63, 62, 24
BAR_X, BAR_Y = 302, 115
CAP_X, CAP_Y, CAP_W, CAP_H = 133, 229, 54, 4
HOUSES, LEAVES = 32, 12  # 建物の印と、替えた印
FLOWS, FLOW = 28, 16  # 流れの矢印: 地図に出す数と、絵の大きさ（元の画素のまま出す）
TABS = ('つながる', 'かわ', 'いけ', 'くさち', 'かいがん')
FONT = 'Garden_msg_size16.bcfnt'
NONE, WHITE4 = (0, 0, 0, 0), (255, 255, 255, 255)
NEAR = 8  # pic の wrap に足すと、拡大した絵をにじませない


def pack_name(name: str, size: int) -> bytes:
    raw = name.encode('ascii')
    if len(raw) >= size + (size == 16):
        raise ValueError(f'名前が長すぎます: {name}')
    return raw.ljust(size, b'\0')


def section(tag: bytes, body: bytes) -> bytes:
    body += b'\0' * (-len(body) % 4)
    return tag + struct.pack('<I', len(body) + 8) + body


class Layout:
    def __init__(self, width: int = SCREEN_W) -> None:
        self.width = width
        self.textures: list[str] = []
        self.materials: list[bytes] = []
        self.panes: list[bytes] = []
        self.names: set[str] = set()
        self.origin = [(width / 2, SCREEN_H / 2)]

    def _base(self, name: str, x: float, y: float, w: float, h: float, alpha: int, shown: bool, scale: tuple[float, float], rotate: float) -> bytes:
        """(x, y) は中心の画素。"""
        if name in self.names:
            raise ValueError(f'同じ名前のペイン: {name}')
        self.names.add(name)
        ox, oy = self.origin[-1]
        return (struct.pack('<4B', int(shown), 4, alpha, 0) + pack_name(name, 16) + b'\0' * 8
                + struct.pack('<10f', x - ox, oy - y, 0, 0, 0, rotate, *scale, w, h))

    def _texture(self, name: str) -> int:
        if name not in self.textures:
            self.textures.append(name)
        return self.textures.index(name)

    def _material(self, name: str, black, white, maps=(), tev: bytes = b'', flags: int = 0) -> int:
        colours = b''.join(bytes(c) for c in (black, white, WHITE4, WHITE4, WHITE4, WHITE4, WHITE4))
        body = pack_name(name, 20) + colours
        if maps:
            count = len(maps)
            body += struct.pack('<I', flags or (count | count << 2 | count << 4))
            for texture, wrap, _ in maps:
                mode = wrap & 3 | (0 if wrap & NEAR else 4)
                body += struct.pack('<HBB', self._texture(texture), mode, mode)
            for _, _, scale in maps:
                body += struct.pack('<5f', 0, 0, 0, *scale)
            # 座標の作り方。2 バイト目が、使う座標の組の番号。i 枚目の絵には i 組目を使う。
            body += b''.join(struct.pack('<4B', 0, i, 0, 0) for i in range(count)) + tev
        else:
            body += struct.pack('<I', 0)
        self.materials.append(body)
        return len(self.materials) - 1

    def group(self, name: str, x: float, y: float, shown: bool = True, scale=(1, 1)) -> None:
        self.panes.append(section(b'pan1', self._base(name, x, y, 4, 4, 255, shown, scale, 0)))
        self.panes.append(section(b'pas1', b''))
        self.origin.append((x, y))

    def end(self) -> None:
        self.panes.append(section(b'pae1', b''))
        self.origin.pop()

    def pic(self, name: str, x: float, y: float, w: float, h: float, texture: str, uv=(0, 0, 1, 1), black=NONE, white=WHITE4, alpha=255, shown=True,
            vertex=None, wrap=0, repeat=(1, 1), rotate=0.0, stripe: str | None = None) -> None:
        """(x, y) は左上の画素。stripe は 2 枚目に敷く縞の絵。"""
        if stripe:
            # 1 枚目 = 形、2 枚目 = 縞。1 段目: 縞の白黒で white と頂点の色（地）を選ぶ。2 段目: 形の濃淡で black（影の色）へ混ぜる。
            # 1 段は「RGB・透明・定数の番号」。入力 0・1 = 絵、4 = 定数、5 = 頂点、6 = 前の段、7 = black。式 4 = 補間、1 = 掛ける。
            tev = struct.pack('<6I', 0x04000154, 0x440, 0x11, 0x04000076, 0x01000656, 0x11)
            index = self._material(name, black, white, ((texture, 0, (1, 1)), (stripe, 1, (1, 1))), tev, 2 | 2 << 2 | 2 << 4 | 2 << 6)
            coords = [uv, (0, 0, w / 32, h / 32)]
        else:
            index = self._material(name, black, white, ((texture, wrap, repeat),))
            coords = [uv]
        body = self._base(name, x + w / 2, y + h / 2, w, h, alpha, shown, (1, 1), rotate)
        body += b''.join(bytes(c) for c in (vertex or (WHITE4,) * 4)) + struct.pack('<HBB', index, len(coords), 0)
        for u0, v0, u1, v1 in coords:
            body += struct.pack('<8f', u0, v0, u1, v0, u0, v1, u1, v1)
        self.panes.append(section(b'pic1', body))

    def nine(self, name: str, x: float, y: float, w: float, h: float, texture: str, size: int, edge: int, colour=WHITE4) -> None:
        """角と辺を伸ばさない 9 枚の枠。絵は size 画素角で、角は edge 画素。"""
        xs, us = (0, edge, w - edge, w), (0, edge / size, 1 - edge / size, 1)
        ys = (0, edge, h - edge, h)
        for j in range(3):
            for i in range(3):
                pw, ph = xs[i + 1] - xs[i], ys[j + 1] - ys[j]
                if pw > 0 and ph > 0:
                    self.pic(f'{name}{j}{i}', x + xs[i], y + ys[j], pw, ph, texture, (us[i], us[j], us[i + 1], us[j + 1]), white=colour)

    def text(self, name: str, x: float, y: float, w: float, h: float, value: str, size: float, colour, bottom=None, room: int = 32, left: bool = False) -> None:
        """(x, y) は箱の中心。size は字の高さ。left: 左揃え。"""
        index = self._material(name, NONE, WHITE4)
        raw = value.encode('utf-16-le') + b'\0\0'
        body = self._base(name, x, y, w, h, 255, True, (1, 1), 0)
        body += struct.pack('<HHHHBBH', max(room * 2, len(raw)), len(raw), index, 0, 3 if left else 4, 0, 0) + struct.pack('<I', 116)
        body += bytes(colour) + bytes(bottom or colour) + struct.pack('<4f', size * .75, size, 0, 0) + raw
        self.panes.append(section(b'txt1', body))

    def build(self) -> bytes:
        def names(tag: bytes, items: list[str]) -> bytes:
            table, blob = [], b''
            for item in items:
                table.append(4 * len(items) + len(blob))
                blob += item.encode('ascii') + b'\0'
            return section(tag, struct.pack('<I', len(items)) + struct.pack(f'<{len(items)}I', *table) + blob)
        table, blob, start = [], b'', 12 + 4 * len(self.materials)
        for material in self.materials:
            table.append(start + len(blob))
            blob += material
        root = section(b'pan1', struct.pack('<4B', 1, 4, 255, 0) + pack_name('RootPane', 16) + b'\0' * 8
                       + struct.pack('<10f', 0, 0, 0, 0, 0, 0, 1, 1, self.width, SCREEN_H))
        parts = [section(b'lyt1', struct.pack('<I2f', 1, self.width, SCREEN_H)), names(b'txl1', self.textures), names(b'fnl1', [FONT]),
                 section(b'mat1', struct.pack('<I', len(self.materials)) + struct.pack(f'<{len(table)}I', *table) + blob),
                 root, section(b'pas1', b''), *self.panes, section(b'pae1', b''), section(b'grp1', pack_name('RootGroup', 16) + struct.pack('<I', 0))]
        data = b''.join(parts)
        return struct.pack('<4sHHIII', b'CLYT', 0xFEFF, 0x14, 0x02020000, 0x14 + len(data), len(parts)) + data


# ---- 自作の絵（RGBA を 4 ビットずつ）----
def rounded(size: int, inset: float, radius: float, x: float, y: float) -> bool:
    lo, hi = inset, size - inset
    if not (lo <= x <= hi and lo <= y <= hi):
        return False
    dx, dy = max(lo + radius - x, 0, x - (hi - radius)), max(lo + radius - y, 0, y - (hi - radius))
    return dx * dx + dy * dy <= radius * radius


def paint(size: int, layers) -> list[tuple[int, int, int, int]]:
    """layers: (内側へ寄せる量, 角の丸み, 色 または None = くり抜く)。1 画素を 4×4 に分けてならす。"""
    out = []
    for y in range(size):
        for x in range(size):
            total = [0, 0, 0, 0]
            for sy in range(4):
                for sx in range(4):
                    colour = None
                    for inset, radius, value in layers:
                        if rounded(size, inset, radius, x + (sx + .5) / 4, y + (sy + .5) / 4):
                            colour = value
                    if colour:
                        for i in range(3):
                            total[i] += colour[i]
                        total[3] += 1
            n = total[3]
            out.append((*(total[i] // n if n else 0 for i in range(3)), n * 255 // 16))
    return out


def tab_rim(width: int, height: int, thick: int) -> list[tuple[int, int, int, int]]:
    """下の角が丸いタブの、左右と下の内側だけの白いふち（64 画素角の左上に置く）。"""
    curve = [0] * 14 + [1, 1, 1, 2, 2, 3, 4, 5, 6, 7, 9, 12]  # 行ごとの、横の引っ込み（幅 52 の時）

    def inside(x: float, y: float) -> bool:
        if y >= height:
            return False
        at = max(0.0, y - .5)
        low = min(int(at), height - 1)
        inset = curve[low] + (curve[min(low + 1, height - 1)] - curve[low]) * (at - low)
        return inset * width / 52 <= x < width - inset * width / 52

    out = []
    for y in range(64):
        for x in range(64):
            count = 0
            for k in range(16):
                px, py = x + (k % 4 + .5) / 4, y + (k // 4 + .5) / 4
                count += inside(px, py) and not all(inside(px + dx, py + dy) for dx, dy in ((-thick, 0), (thick, 0), (0, thick), (-thick, thick), (thick, thick)))
            out.append((255, 252, 236, count * 255 // 16))
    return out


def bclim(size: int, pixels) -> bytes:
    data = bytearray(size * size * 2)
    for y in range(size):
        for x in range(size):
            morton = sum(((x >> b) & 1) << 2 * b | ((y >> b) & 1) << 2 * b + 1 for b in range(3))
            r, g, b, a = ((c * 15 + 127) // 255 for c in pixels[y * size + x])
            struct.pack_into('<H', data, 2 * ((y // 8 * (size // 8) + x // 8) * 64 + morton), r << 12 | g << 8 | b << 4 | a)
    return (bytes(data) + struct.pack('<4sHHIII', b'CLIM', 0xFEFF, 0x14, 0x02020000, len(data) + 40, 1)
            + struct.pack('<4sIHHII', b'imag', 0x10, size, size, 8, len(data)))


def edge_tile(ground, bands) -> bytes:
    """外周の区画の絵（32 画素角）。ゲームの地図では画面の外なので、絵が無い。bands: (x0, y0, x1, y1, 色)。"""
    pixels = [(*ground, 255)] * (32 * 32)
    for x0, y0, x1, y1, colour in bands:
        for y in range(y0, y1):
            for x in range(x0, x1):
                pixels[y * 32 + x] = (*colour, 255)
    return bclim(32, pixels)


def edge_images() -> dict[str, bytes]:
    cliff, dark, grass, water, rail, tie = (138, 96, 24), (98, 66, 16), (116, 192, 76), (108, 188, 236), (70, 70, 78), (232, 232, 232)
    path = ((0, 9, 32, 23, dark), (0, 10, 32, 22, grass))
    river = ((0, 9, 32, 23, dark), (0, 10, 32, 22, water))
    sea = ((0, 11, 32, 32, dark), (0, 12, 32, 32, water))
    track = ((0, 0, 32, 20, grass), (0, 19, 32, 21, dark), (0, 24, 32, 29, rail), *((x, 25, x + 4, 28, tie) for x in range(1, 32, 8)))
    tiles = {0x9A: (), 0xA4: (), 0x9B: path, 0xA5: path, 0x9C: river, 0xA6: river, 0x9D: sea, 0xA7: sea, 0xA0: track, 0xA2: track,
             0xA8: (*track, (0, 0, 32, 20, water))}
    return {f'own_{number:02X}.bclim': edge_tile(cliff, bands) for number, bands in tiles.items()}


def flow_arrow(shape: int) -> list[tuple[int, int, int, int]]:
    """流れの矢印（16 画素角の真ん中に、元の画素のまま置く）。"""
    rows, colour = terrain_arrows.SHAPES[shape], terrain_arrows.COLOUR
    left, top = (16 - len(rows[0])) // 2, (16 - len(rows)) // 2
    hit = {(left + x, top + y) for y, row in enumerate(rows) for x, c in enumerate(row) if c == '#'}
    return [(*colour, 255 if (x, y) in hit else 0) for y in range(16) for x in range(16)]


def images() -> dict[str, bytes]:
    wood, light = (150, 88, 30), (232, 160, 74)
    return {
        'own_white.bclim': bclim(8, [WHITE4] * 64),
        'own_round.bclim': bclim(32, paint(32, ((0, 11, (255, 255, 255)),))),
        'own_frame.bclim': bclim(64, paint(64, ((0, 17, wood), (1, 16, light), (3, 14, (214, 136, 54)), (5, 12, (140, 82, 30)), (6, 11, (255, 249, 230))))),
        'own_ring.bclim': bclim(32, paint(32, ((0, 6, (255, 200, 0)), (5, 2, None)))),
        'own_rim.bclim': bclim(64, tab_rim(TAB_W, TAB_H + 2, 2)),
        **{f'own_flow{shape}.bclim': bclim(16, flow_arrow(shape)) for shape in range(len(terrain_arrows.SHAPES))},
        **edge_images(),
    }


# ---- 画面 ----
def ring(layout: Layout, name: str, x: float, y: float, size: float) -> None:
    layout.group(name, x + size / 2, y + size / 2, shown=False)
    layout.nine(name, x, y, size, size, 'own_ring.bclim', 32, 8)
    layout.end()


def tab(a: Layout, i: int, label: str, colour: int) -> None:
    """上から下がるタブ。i = 名前と並びの番号、colour = 色の組の番号。"""
    shape, uv = 'my_men_tab_00.bclim', (6 / 64, 5 / 32, 58 / 64, 31 / 32)  # 上の 2 画素は、押して下がった時に見える所
    hi = ((255, 146, 104), (86, 190, 236), (64, 200, 184), (136, 204, 84), (246, 190, 72))[colour]
    lo = ((206, 84, 60), (38, 128, 190), (20, 136, 132), (78, 148, 44), (206, 136, 32))[colour]
    stripe = ((255, 184, 146), (146, 220, 250), (132, 228, 212), (184, 230, 132), (255, 220, 130))[colour]
    edge = ((176, 74, 52), (31, 111, 168), (18, 122, 120), (74, 132, 40), (168, 105, 26))[colour]
    dull = lambda c, to, t: tuple(int(p + (q - p) * t) for p, q in zip(c, to))
    x = TAB_X + i * TAB_DX
    a.pic(f'tsh{i}', x + 2, 2, TAB_W, TAB_H, shape, uv, white=(80, 40, 0, 255), black=(80, 40, 0, 0), alpha=60)
    a.group(f'tb{i}', x + TAB_W / 2, 0)
    a.pic(f't{i}', x, -2, TAB_W, TAB_H + 2, shape, uv, white=(*dull(hi, (150, 120, 90), .18), 255), black=(*dull(lo, (110, 80, 60), .16), 0))
    # 選択中: 地・縞・影の色を別に持つ。白いふちは、上から重ねる
    ground, light = dull(hi, lo, .10), dull(stripe, WHITE4, .62)
    a.pic(f's{i}', x, -2, TAB_W, TAB_H + 2, shape, uv, white=(*light, 255), black=(*lo, 0), shown=False, vertex=((*ground, 255),) * 4,
          stripe='my_cmn_BaseStripeL8_01.bclim')
    a.pic(f'w{i}', x, -2, 64, 64, 'own_rim.bclim', shown=False)
    a.text(f'y{i}', x + TAB_W / 2 + 1, 12, TAB_W, 16, label, 15, (*edge, 255))
    a.text(f'x{i}', x + TAB_W / 2, 11, TAB_W, 16, label, 15, WHITE4)
    a.end()


def main_layout() -> bytes:
    a = Layout()
    flat = 'own_white.bclim'
    a.pic('Back', -56, 0, 432, 240, 'my_mvm_check.bclim', (0, 0, 6.75, 3.75), wrap=1, vertex=(WHITE4, WHITE4, (255, 240, 190, 255), (255, 240, 190, 255)))
    # 地図: 木の枠・区画・家・替えた印
    a.group('N_Map', 105, 115)
    a.pic('MapSh', 6, 30, 204, 176, flat, white=(80, 40, 0, 255), alpha=70)
    for i, (n, colour) in enumerate(((0, (166, 104, 40, 255)), (1, (240, 178, 98, 255)), (3, (140, 84, 30, 255)), (4, (150, 208, 118, 255)))):
        a.pic(f'MapF{i}', 3 + n, 27 + n, 204 - 2 * n, 176 - 2 * n, flat, white=colour)
    for i in range(42):
        a.pic(f'm{i:02d}', MAP_X + i % 7 * CELL, MAP_Y + i // 7 * CELL, ACRE, ACRE, 'grd_F_0.bclim')
    for i in range(FLOWS):
        a.pic(f'f{i:02d}', 0, 0, FLOW, FLOW, 'own_flow0.bclim', shown=False)
    for i in range(HOUSES):
        a.pic(f'h{i:02d}', 0, 0, 16, 16, 'tc_mpi_A_00.bclim', (0, 0, .25, .25), shown=False)
    for i in range(LEAVES):
        a.pic(f'k{i:02d}', 0, 0, 16, 16, 'ny_pct_leaf.bclim', white=(20, 110, 40, 255), black=(20, 110, 40, 0), shown=False)
        a.pic(f'l{i:02d}', 0, 0, 13, 13, 'ny_pct_leaf.bclim', white=(255, 255, 255, 255), black=(255, 255, 255, 0), shown=False)
    ring(a, 'RingM', MAP_X - 4.5, MAP_Y - 4.5, ACRE + 9)
    a.end()
    # 候補の一覧
    a.group('N_List', 264, 115)
    a.pic('ListSh', 219, 33, 101, 173, flat, white=(80, 40, 0, 255), alpha=60)
    a.nine('ListF', 211, 26, 107, 178, 'own_frame.bclim', 64, 18)
    for i in range(8):
        x, y = LIST_X + i % 2 * LIST_DX, LIST_Y + i // 2 * LIST_DY
        a.pic(f'b{i}', x - 1, y - 1, LIST_PIC + 2, LIST_PIC + 2, flat, white=(196, 140, 60, 255))
        a.pic(f'c{i}', x, y, LIST_PIC, LIST_PIC, 'grd_F_0.bclim')
        a.pic(f'g{i}', x, y, FLOW, FLOW, 'own_flow0.bclim', shown=False)
    ring(a, 'RingL', LIST_X - 4.5, LIST_Y - 4.5, LIST_PIC + 9)
    # 送りの棒はゲームの共通のスクロールバー（scroll_bar）を使うので、ここには無い
    a.end()
    # 種類のタブ。t = ふだん、s = 選択中（縞）、w = 選択中の白いふち、y・x = 字の影と字
    a.group('N_Tabs', 160, 0)
    for i, label in enumerate(TABS):
        tab(a, i, label, i)
    a.end()
    # 容量。左右のボタンはゲームの共通のボタン（common_button）を使うので、ここには無い
    a.group('N_Foot', 160, 223)
    a.nine('CapO', 123, 211, 74, 28, 'own_round.bclim', 32, 12, (224, 150, 40, 255))
    a.nine('CapI', 125, 213, 70, 24, 'own_round.bclim', 32, 12, (255, 250, 226, 255))
    a.text('CapT', 160, 220, 70, 14, '容量 000%', 12, (107, 63, 18, 255))
    a.pic('CapB', CAP_X, CAP_Y, CAP_W, CAP_H, flat, white=(214, 190, 140, 255))
    a.pic('CapF', CAP_X, CAP_Y, CAP_W, CAP_H, flat, white=(255, 160, 30, 255))
    a.end()
    a.pic('Hand', 0, 0, 32, 32, 'tc_crsl_hand_c.bclim', shown=False)
    return a.build()


def ask_layout() -> bytes:
    """飾りの無い確認の窓。"""
    a = Layout()
    ink = (74, 58, 38, 255)
    a.pic('Dim', 0, 0, 320, 240, 'own_white.bclim', white=(0, 0, 0, 255), alpha=120)
    a.group('N_Ask', 160, 118)
    a.nine('BoxO', 32, 72, 256, 94, 'own_round.bclim', 32, 12, (150, 130, 100, 255))
    a.nine('BoxI', 33, 73, 254, 92, 'own_round.bclim', 32, 12, (255, 253, 245, 255))
    a.text('Line0', 160, 90, 240, 20, '', 18, ink, room=40)
    a.text('Line1', 160, 108, 240, 20, '', 18, ink, room=40)
    a.end()
    return a.build()


def array(name: str, data: bytes) -> str:
    rows = [', '.join(str(b) for b in data[i:i + 32]) for i in range(0, len(data), 32)]
    return f'alignas(4) inline constexpr unsigned char {name}[] = {{\n    ' + ',\n    '.join(rows) + '};\n'


def write(path: Path, text: str) -> None:
    """中身が変わった時だけ書く。"""
    if not path.exists() or path.read_text(encoding='utf-8') != text:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding='utf-8', newline='\n')


def header() -> str:
    constants = ''.join(f'inline constexpr int {k} = {v};\n' for k, v in (
        ('MapX', MAP_X), ('MapY', MAP_Y), ('Cell', CELL), ('Acre', ACRE), ('ListX', LIST_X), ('ListY', LIST_Y), ('ListDx', LIST_DX), ('ListDy', LIST_DY),
        ('ListPic', LIST_PIC), ('TabX', TAB_X), ('TabDx', TAB_DX), ('TabW', TAB_W), ('TabH', TAB_H), ('BarX', BAR_X), ('BarY', BAR_Y),
        ('CapX', CAP_X), ('CapY', CAP_Y), ('CapW', CAP_W), ('CapH', CAP_H), ('Houses', HOUSES), ('Leaves', LEAVES),
        ('Flows', FLOWS), ('Flow', FLOW)))
    pictures = images()
    out = '// terrain_layout.py が作る。編集しない。\n#pragma once\nnamespace gohan::game::terrain::layout {\n' + constants
    out += 'struct Arrow { unsigned char number, x, y, shape; }; // x・y は、区画の辺を 128 とした矢印の中心\ninline constexpr Arrow Arrows[] = {'
    out += ', '.join('{%d, %d, %d, %d}' % place for place in terrain_arrows.PLACES) + '};\n'
    out += array('Main', main_layout()) + array('Ask', ask_layout())
    for i, data in enumerate(pictures.values()):
        out += array(f'Image{i}', data)
    out += 'struct Own { const char *name; const unsigned char *data; unsigned bytes; };\ninline constexpr Own Images[] = {'
    out += ', '.join(f'{{"{name}", Image{i}, sizeof(Image{i})}}' for i, name in enumerate(pictures)) + '};\n}\n'
    return out


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True)
    write(parser.parse_args().out, header())


if __name__ == '__main__':
    main()
