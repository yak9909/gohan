#!/usr/bin/env python3
"""マップエディターの下画面のレイアウトと、自作の小さな絵を作る。ゲームの絵は名前で指すだけで、中身は入れない。座標は下画面の画素（左上が 0, 0）。"""
from __future__ import annotations

import argparse
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import grass_layout as parts  # noqa: E402
import terrain_layout as base  # noqa: E402

NEAR, WHITE4 = base.NEAR, base.WHITE4
INK, WOOD, SHADE, CREAM, FLAT = parts.INK, parts.WOOD, parts.SHADE, parts.CREAM, parts.FLAT
MAP_X, MAP_Y, MAP_W, MAP_H, SIDE = 7, 7, 216, 168, 256  # SIDE: 地図の絵の大きさ
MARKS = 32
FOOT_Y, FOOT_H = 184, 53  # 下の欄。ボタン・絵・名前の真ん中を、欄の真ん中にそろえる
FOOT_MID = FOOT_Y + FOOT_H / 2
KEY_W, KEY_H, KEY_GAP, SIZE_X = 21, 19, 2, 271.5  # 広さのボタンと、その真ん中
BAG_COLUMNS, BAG_X, BAG_DX, BAG_ROWS, BAG_BOTTOM = 8, 27, 38, (45, 104, 144), 171  # 持ち物: 穴の並びと、緑の地の下の端
SLOTS = BAG_COLUMNS * len(BAG_ROWS)
# 触れる部品: 名前、見える所（x, y, 幅, 高さ）。並びは C++ 側の Part と同じ。
KEYS = SIZE_X - (3 * KEY_W + 2 * KEY_GAP) / 2
BUTTONS = (*((f'm{i}', 233, 3 + 36 * i, 84, 31) for i in range(4)), ('cl', 233, 151, 84, 28), ('ho', 196, 11, 23, 23), ('zo', 169, 148, 23, 23), ('zi', 196, 148, 23, 23),
           ('kd', KEYS, FOOT_MID - KEY_H / 2, KEY_W, KEY_H), ('ku', KEYS + 2 * (KEY_W + KEY_GAP), FOOT_MID - KEY_H / 2, KEY_W, KEY_H), ('it', 12, FOOT_Y + 6, 40, 40))
RECT = {name: rect for name, *rect in BUTTONS}
MODES = (('配置', 'my_edt_Ipen_01.bclim', 24, CREAM, (62, 136, 34)), ('削除', 'own_eraser.bclim', 26, (255, 255, 255), CREAM),
         ('選択', 'own_select.bclim', 28, (255, 255, 255), CREAM), ('スポイト', 'own_spuit.bclim', 26, (255, 255, 255), CREAM))


def frame(a: base.Layout) -> None:
    """地図の木の枠。"""
    a.pic('MapSh', MAP_X - 1, MAP_Y - 1, MAP_W + 8, MAP_H + 8, FLAT, white=SHADE, alpha=70)
    for i, (n, colour) in enumerate(((4, WOOD), (3, (240, 178, 98, 255)), (1, (140, 84, 30, 255)))):
        a.pic(f'MapF{i}', MAP_X - n, MAP_Y - n, MAP_W + 2 * n, MAP_H + 2 * n, FLAT, white=colour)


def bag(a: base.Layout) -> None:
    """簡単な持ち物。地・ギザギザ・穴の絵と色は、ゲームの持ち物の画面と同じ。"""
    green, edge = (60, 175, 85, 255), (35, 140, 15, 0)
    a.pic('BagG', 0, 0, 320, BAG_BOTTOM, FLAT, white=green)
    a.pic('BagZ', 0, BAG_BOTTOM, 320, 12, 'im_cmn_toge_00.bclim', (-9.5, 1, 10.5, 0), white=green, black=edge, wrap=2)
    for i in range(SLOTS):
        x, y = BAG_X + i % BAG_COLUMNS * BAG_DX, BAG_ROWS[i // BAG_COLUMNS]
        a.pic(f'b{i:02d}', x - 32, y - 32, 64, 64, 'my_cmn_itm_hole.bclim', (0, 0, 2, 1), white=(128, 205, 95, 255), black=(10, 85, 28, 0), wrap=2, rotate=40)
    for i in range(SLOTS):  # 絵は、組んだ後に C++ がメモリから直接貼る（白い絵は仮）
        x, y = BAG_X + i % BAG_COLUMNS * BAG_DX, BAG_ROWS[i // BAG_COLUMNS]
        a.pic(f'c{i:02d}', x - 16, y - 16, 32, 32, FLAT, shown=False, wrap=NEAR)
    a.pic('BagL', 9, 66, 302, 1, FLAT, white=(150, 220, 130, 255), alpha=150)
    for name, y, text in (('BagA', 16, '最近使ったアイテム'), ('BagB', 75, 'もちもの')):
        a.text(name + 'S', 109, y + 1, 200, 16, text, 15, (20, 100, 45, 255), left=True)
        a.text(name, 108, y, 200, 16, text, 15, (240, 255, 215, 255), left=True)


def ring(a: base.Layout, name: str, x: float, y: float) -> None:
    """選んでいる物の縞の輪。色はゲームの持ち物の画面と同じ。C++ が絵の座標を回す。"""
    a.pic(name, x - 32, y - 32, 64, 64, 'my_cmn_slct_item.bclim', white=(255, 205, 0, 255), black=(255, 245, 0, 0), shown=False,
          vertex=(WHITE4, WHITE4, (255, 220, 205, 255), (255, 220, 205, 255)))


def main_layout() -> bytes:
    a = base.Layout()
    cream = (255, 240, 190, 255)
    a.pic('Back', -56, 0, 432, 240, 'my_mvm_check.bclim', (0, 0, 6.75, 3.75), wrap=1, vertex=(WHITE4, WHITE4, cream, cream))
    a.group('N_Map', MAP_X + MAP_W / 2, MAP_Y + MAP_H / 2)
    frame(a)
    a.pic('Map', MAP_X, MAP_Y, MAP_W, MAP_H, FLAT, (0, 0, MAP_W / SIDE, MAP_H / SIDE), wrap=NEAR)
    for i in range(MARKS):
        a.pic(f'h{i:02d}', MAP_X, MAP_Y, 16, 16, 'tc_mpi_A_00.bclim', shown=False, wrap=NEAR)
    for i in range(8):  # 広さの枠: 外側の濃い線 4 本と、内側の白い線 4 本
        a.pic(f'e{i}', MAP_X, MAP_Y, 1, 1, FLAT, white=(60, 40, 20, 255) if i < 4 else WHITE4, shown=False)
    parts.dark(a, 'ho', 'own_house.bclim', 20, corner=7, rect=RECT['ho'])
    parts.dark(a, 'zo', 'my_pct_zoomD.bclim', 20, corner=7, rect=RECT['zo'])
    parts.dark(a, 'zi', 'my_pct_zoomU.bclim', 20, corner=7, rect=RECT['zi'])
    parts.field(a, 'zm', 139, 151, 26, 17, '×12', 13)
    a.end()
    a.group('N_Tool', 275, 91)
    for i, (text, icon, size, white, black) in enumerate(MODES):
        parts.dark(a, f'm{i}', icon, size, white=white, black=black, rect=RECT[f'm{i}'], text=text, centre=17, size_text=17 if len(text) < 3 else 14)
    parts.common(a, 'cl', 'とじる', rect=RECT['cl'])
    a.end()
    a.group('N_Bag', 160, 0, shown=False)
    bag(a)
    ring(a, 'RingB', BAG_X, BAG_ROWS[0])
    a.end()
    a.group('N_Foot', 160, FOOT_MID)
    a.nine('FO', 3, FOOT_Y, 314, FOOT_H, parts.ROUND, 32, 12, (224, 150, 40, 255))
    a.nine('FI', 5, FOOT_Y + 2, 310, FOOT_H - 4, parts.ROUND, 32, 11, (255, 250, 226, 255))
    a.pic('Hole', 0, FOOT_MID - 32, 64, 64, 'my_cmn_itm_hole.bclim', (0, 0, 2, 1), wrap=2, white=(214, 188, 130, 255), black=(168, 128, 70, 0))
    a.pic('Now', 16, FOOT_MID - 16.5, 32, 32, FLAT, shown=False, wrap=NEAR)
    ring(a, 'RingF', 32, FOOT_MID)
    a.text('ItL', 108, FOOT_MID - 10, 100, 14, 'アイテム', 13, INK, left=True)
    a.text('ItT', 135, FOOT_MID + 8, 154, 20, '', 18, INK, left=True, room=40)
    a.pic('Bar', 226, FOOT_MID - 17.5, 1, 35, FLAT, white=(224, 190, 130, 255))
    parts.key(a, 'kd', 'ー', rect=RECT['kd'], size=15)
    parts.key(a, 'ku', '＋', rect=RECT['ku'], size=15)
    parts.field(a, 'sz', KEYS + KEY_W + KEY_GAP, FOOT_MID - KEY_H / 2, KEY_W, KEY_H, '1', 14)
    a.text('SzL', SIZE_X, FOOT_MID + KEY_H / 2 + 7.5, 90, 14, '広さ', 12, INK)
    a.end()
    return a.build()


# ---- 自作の絵 ----
def images() -> dict[str, bytes]:
    box = lambda x0, y0, x1, y1: ((x0, y0), (x1, y0), (x1, y1), (x0, y1))
    select = [box(*r) for r in ((6, 7, 12, 9.5), (6, 7, 8.5, 13), (20, 7, 26, 9.5), (23.5, 7, 26, 13), (6, 22.5, 12, 25), (6, 19, 8.5, 25), (20, 22.5, 26, 25), (23.5, 19, 26, 25),
                                (14, 7, 18, 9.5), (14, 22.5, 18, 25), (6, 14.5, 8.5, 17.5), (23.5, 14.5, 26, 17.5))]
    spuit = (((16, 11), (21, 16), (12, 25), (9, 26), (7, 27), (5, 25), (6, 23), (7, 20)), ((14.8, 7.6), (24.4, 17.2), (22, 19.6), (12.4, 10)),
             ((18.5, 10), (22, 5.8), (24.5, 5), (27, 7.5), (26.2, 10), (22, 13.5)))
    shared = {name: data for name, data in parts.images().items() if name != 'own_grid.bclim'}
    return {**shared, 'own_select.bclim': parts.shape(select), 'own_spuit.bclim': parts.shape(spuit, (((16, 14), (18, 16), (11, 23), (9, 23), (9, 21)),))}


def header() -> str:
    out = '// map_layout.py が作る。編集しない。\n#pragma once\nnamespace gohan::game::map::layout {\n'
    out += ''.join(f'inline constexpr int {k} = {v};\n' for k, v in (
        ('MapX', MAP_X), ('MapY', MAP_Y), ('MapW', MAP_W), ('MapH', MAP_H), ('Side', SIDE), ('Marks', MARKS), ('BagColumns', BAG_COLUMNS), ('BagX', BAG_X), ('BagDx', BAG_DX),
        ('BagBottom', BAG_BOTTOM), ('Slots', SLOTS), ('FootY', FOOT_Y)))
    out += f'inline constexpr int BagRows[] = {{{", ".join(map(str, BAG_ROWS))}}};\n'
    out += 'struct Button { const char *name; float x, y, w, h; };\ninline constexpr Button Buttons[] = {'
    out += ', '.join('{"%s", %sf, %sf, %sf, %sf}' % (name, *(float(v) for v in rect)) for name, *rect in BUTTONS) + '};\n'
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
