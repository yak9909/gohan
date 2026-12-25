"""地形エディターのレイアウトの形と、自作の絵を確かめる。"""
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/gohan_tools/codegen'))
import terrain_layout as layout  # noqa: E402


def sections(data):
    magic, order, head, _, size, count = struct.unpack_from('<4sHHIII', data)
    assert (magic, order, head, size) == (b'CLYT', 0xFEFF, 0x14, len(data))
    out, at = [], head
    for _ in range(count):
        tag, length = struct.unpack_from('<4sI', data, at)
        assert length % 4 == 0 and length >= 8
        out.append((tag, data[at:at + length]))
        at += length
    assert at == len(data)
    return out


def test_layouts_are_well_formed():
    for data in (layout.main_layout(), layout.ask_layout()):
        parts = sections(data)
        tags = [tag for tag, _ in parts]
        assert tags[:5] == [b'lyt1', b'txl1', b'fnl1', b'mat1', b'pan1'] and tags[-1] == b'grp1'
        assert tags.count(b'pas1') == tags.count(b'pae1')
        names = [body[12:28].rstrip(b'\0') for tag, body in parts if tag in (b'pan1', b'pic1', b'txt1')]
        assert len(names) == len(set(names))
        materials = struct.unpack_from('<I', dict(parts)[b'mat1'], 8)[0]
        used = [struct.unpack_from('<H', body, 92 if tag == b'pic1' else 80)[0] for tag, body in parts if tag in (b'pic1', b'txt1')]
        assert sorted(used) == list(range(materials))
        for tag, body in parts:
            if tag == b'txt1':
                room, length = struct.unpack_from('<HH', body, 76)
                assert length <= room and body[116 + length - 2:116 + length] == b'\0\0'


def test_each_picture_uses_its_own_coordinates():
    """縞のタブは絵が 2 枚。2 枚目が 1 枚目の座標を使うと、縞が出ずに色が淡くなる。"""
    mat = dict(sections(layout.main_layout()))[b'mat1']
    double = 0
    for at in struct.unpack_from(f'<{struct.unpack_from("<I", mat, 8)[0]}I', mat, 12):
        flags = struct.unpack_from('<I', mat, at + 48)[0]
        maps, transforms, generators = flags & 3, flags >> 2 & 3, flags >> 4 & 3
        assert maps == transforms == generators
        first = at + 52 + 4 * maps + 20 * transforms
        assert [mat[first + 4 * i + 1] for i in range(generators)] == list(range(generators))
        double += maps == 2
    assert double == len(layout.TABS)


def test_pictures():
    pictures = layout.images()
    assert len(pictures) == 16 + 8 # 8 方向の流れの矢印
    assert sum(name.startswith('own_flow') for name in pictures) == 8
    for name, data in pictures.items():
        width, height, kind, size = struct.unpack_from('<HHII', data, len(data) - 12)
        assert name.startswith('own_') and width == height and kind == 8 and size == width * height * 2 == len(data) - 40
    ring = layout.paint(32, ((0, 6, (1, 2, 3)), (4, 2, None)))
    assert ring[0][3] == 0 and ring[16][3] == 255 and ring[16 * 32 + 16][3] == 0


def test_header_is_stable():
    assert layout.header() == layout.header()
