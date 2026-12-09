"""自作の UI のドット絵。点は透明、W は白、K は指の縁。"""

FINGER = [
    '....KKKK.....',
    '...KWWWWK....',
    'KKKKWWWWKKKK.',
    'KWWWWWWWWWWWK',
    'KKKKWWWWWWWWK',
    '...KWWWWWWWWK',
    '...KWWWWWWWK.',
    '...KKKKKKKK..',
]

CHEVRON = ['W...', 'WW..', '.WW.', '..WW', '.WW.', 'WW..', 'W...']

ARROW_L = ['..W', '.WW', 'WWW', '.WW', '..W']

ARROW_R = ['W..', 'WW.', 'WWW', 'WW.', 'W..']

ARROW_U = ['..W..', '.WWW.', 'WWWWW']

ARROW_D = ['WWWWW', '.WWW.', '..W..']

CHECK = ['.......W', '......WW', 'W....WW.', 'WW..WW..', '.WWWW...', '..WW....']

BANG = ['WW', 'WW', 'WW', 'WW', '..', 'WW']

LOCK = ['.WWW.', 'W...W', 'W...W', 'WWWWW', 'WW.WW', 'WW.WW', 'WWWWW']

DOT = ['.WW.', 'WWWW', 'WWWW', '.WW.']

PLUS = ['..W..', '..W..', 'WWWWW', '..W..', '..W..']

# お気に入りの星（7×7）。K は縁、W は中。
STAR = [
    '...K...',
    '..KWK..',
    'KKKWKKK',
    'KWWWWWK',
    '.KWWWK.',
    '.KWKWK.',
    '.KK.KK.',
]

# 操作のリストから行への指し（5×9、白い三角。頂点色で色を付ける）。
POINTER = ['....W', '...WW', '..WWW', '.WWWW', 'WWWWW', '.WWWW', '..WWW', '...WW', '....W']

# START の字（3×5）。START の印（D.12.5）の中に 4 画素ごとに置く。
START_WORD = 'START'
START_LETTERS = {
    'S': ['WWW', 'W..', 'WWW', '..W', 'WWW'],
    'T': ['WWW', '.W.', '.W.', '.W.', '.W.'],
    'A': ['.W.', 'W.W', 'WWW', 'W.W', 'W.W'],
    'R': ['WW.', 'W.W', 'WW.', 'W.W', 'W.W'],
}

# 複数選択の箱（9×9）。四隅の 1 画素を落として角を少し丸める（D.12.4）。K は縁、F は中、✓ の画素は CHECK_MARK。
CHECK_BOX = [
    '.KKKKKKK.',
    'KFFFFFFFK',
    'KFFFFFFFK',
    'KFFFFFFFK',
    'KFFFFFFFK',
    'KFFFFFFFK',
    'KFFFFFFFK',
    'KFFFFFFFK',
    '.KKKKKKK.',
]
# ✓ の画素（x, y）。箱の中の 5×5 で、(2, 2) から書く。
CHECK_MARK = {(6, 2), (5, 3), (6, 3), (2, 4), (4, 4), (5, 4), (2, 5), (3, 5), (4, 5), (3, 6)}

LETTER = {  # ボタンの字（5x7。美咲の半角は 3 画素幅で丸の中では細すぎるので自作）
    'A': ['.WWW.', 'W...W', 'W...W', 'WWWWW', 'W...W', 'W...W', 'W...W'],
    'B': ['WWWW.', 'W...W', 'WWWW.', 'W...W', 'W...W', 'W...W', 'WWWW.'],
    'X': ['W...W', 'W...W', '.W.W.', '..W..', '.W.W.', 'W...W', 'W...W'],
    'Y': ['W...W', 'W...W', '.W.W.', '..W..', '..W..', '..W..', '..W..'],
    'L': ['W....', 'W....', 'W....', 'W....', 'W....', 'W....', 'WWWWW'],
    'R': ['WWWW.', 'W...W', 'W...W', 'WWWW.', 'W.W..', 'W..W.', 'W...W'],
}


# デスクトップのカーソル（Windows XP 風の形を自作。画像は写していない）。K は黒の縁、W は白、S は右下の影。
# 矢印の先（左上の画素）が位置。両向き矢印は中心が位置（CURSOR_HOTSPOTS）。
CURSOR_ARROW = [
    'K..........',
    'KK.........',
    'KWK........',
    'KWWK.......',
    'KWWWK......',
    'KWWWWK.....',
    'KWWWWWK....',
    'KWWWWWWK...',
    'KWWWWWWWK..',
    'KWWWWWWWWK.',
    'KWWWWWKKKKK',
    'KWWKWWK....',
    'KWK.KWWK...',
    'KK..KWWK...',
    'K....KWWK..',
    '.....KWWK..',
    '......KK...',
]


def _outlined(white, width, height):
    """白の画素の集まりに、上下左右で接する所を黒の縁（1 画素）として足す。"""
    rows = [['.'] * width for _ in range(height)]
    for x, y in white:
        rows[y][x] = 'W'
    for x, y in white:
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            nx, ny = x + dx, y + dy
            if 0 <= nx < width and 0 <= ny < height and rows[ny][nx] == '.':
                rows[ny][nx] = 'K'
    return [''.join(r) for r in rows]


def _double_arrow(length, head):
    """横の両向き矢印（白の芯 1 画素、頭は高さ 2×head+1 の三角）。縁を足す前の白の画素を返す。"""
    mid = head + 1
    white = {(x, mid) for x in range(1, length - 1)}
    for i in range(head + 1):  # 頭: 先端から i 画素の所で縦に ±i
        for d in range(-i, i + 1):
            white.add((1 + i, mid + d))
            white.add((length - 2 - i, mid + d))
    return white, length, 2 * mid + 1


def _cursor_shapes():
    white, w, h = _double_arrow(15, 3)
    ew = _outlined(white, w, h)
    ns = [''.join(ew[y][x] for y in range(len(ew))) for x in range(len(ew[0]))]
    # 斜め（左上↘右下）: 対角線の芯と、両端の直角三角形の頭。
    size, head = 13, 4
    diag = {(i, i) for i in range(1, size - 1)}
    for x in range(1, 1 + head + 1):
        for y in range(1, 1 + head + 1):
            if x + y <= 2 + head:
                diag.add((x, y))
                diag.add((size - 1 - x, size - 1 - y))
    nwse = _outlined(diag, size, size)
    nesw = [row[::-1] for row in nwse]
    return {'cursor.arrow': CURSOR_ARROW, 'cursor.ew': ew, 'cursor.ns': ns, 'cursor.nwse': nwse, 'cursor.nesw': nesw}


def with_shadow(rows):
    """右下へ 1 画素ずらした影（S）を足す。大きさは 1 画素ずつ増える。"""
    h, w = len(rows), len(rows[0])
    out = [['.'] * (w + 1) for _ in range(h + 1)]
    for y, row in enumerate(rows):
        for x, c in enumerate(row):
            # 影は形の外（その行で右に形の画素が無い所）にだけ落とす。矢印の切れ込みの内側は汚れて見える。
            below = rows[y + 1] if y + 1 < h else ''
            outside = all(ch == '.' for ch in below[x + 1:])
            if c != '.' and out[y + 1][x + 1] == '.' and outside:
                out[y + 1][x + 1] = 'S'
    for y, row in enumerate(rows):
        for x, c in enumerate(row):
            if c != '.':
                out[y][x] = c
    return [''.join(r) for r in out]


CURSORS = {name: with_shadow(rows) for name, rows in _cursor_shapes().items()}
# 位置に当たる画素（絵の左上から）。
CURSOR_HOTSPOTS = {'cursor.arrow': (0, 0), 'cursor.ew': (7, 4), 'cursor.ns': (4, 7), 'cursor.nwse': (6, 6), 'cursor.nesw': (6, 6)}
