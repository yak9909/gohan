import struct
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools'))
from gohan_tools import darc, hhd_resources

ARC = darc.pack({'blyt/a.bclyt': b'abc'})


def icons(ids=(5, 9)):
    start = 0x80
    index = b''.join(struct.pack('<HHI', ident, 0, start + i * 4096) for i, ident in enumerate(ids))
    head = struct.pack('<8s6I', b'HHDICN1\0', 1, len(ids), 32, 8, start, 4096)
    return (head + index).ljust(start, b'\0') + bytes(4096 * len(ids))


def items():
    body = struct.pack('<2B3H', 1, 0, 0, 1, 0) + struct.pack('<2H32s', 0, 2, b'a.bclim') + struct.pack('<4H', 5, 1, 9, 2)
    return struct.pack('<8s6HI', b'GOHITEM\0', 1, 1, 1, 2, 15, 0, 24 + len(body)) + body


def fill(folder, **replace):
    for name in hhd_resources.FILES:
        data = icons() if name == 'hhd_icons.bin' else items() if name == 'hhd_items.bin' else ARC
        (folder / name).write_bytes(replace.get(name.replace('.', '_'), data))


def test_copies_valid_files(tmp_path):
    fill(tmp_path)
    rows = hhd_resources.build(tmp_path, tmp_path / 'out')
    assert [row['output'] for row in rows] == list(hhd_resources.FILES)
    for name in hhd_resources.FILES:
        assert (tmp_path / 'out' / name).read_bytes() == (tmp_path / name).read_bytes()
    assert rows[0]['input_sha256'] == rows[0]['output_sha256']
    hhd_resources.remove(tmp_path / 'out')
    assert not list((tmp_path / 'out').iterdir())


@pytest.mark.parametrize('name,data', [
    ('hhd_decorate_arc', b''), ('hhd_decorate_arc', b'darc'), ('hhd_decorate_arc', b'x' * 64),
    ('hhd_decorate_arc', darc.pack({'a': b'1'}) + b'0'), ('hhd_decorate_arc', darc.pack({'a': bytes(0x10000)})),
    ('hhd_icons_bin', icons()[:-1]), ('hhd_icons_bin', icons((9, 5))), ('hhd_icons_bin', b'x' * 64), ('hhd_icons_bin', b''),
    ('hhd_items_bin', items() + b'0'), ('hhd_items_bin', b'x' * 24), ('hhd_items_bin', b''),
])
def test_rejects_bad_file_without_writing(tmp_path, name, data):
    fill(tmp_path, **{name: data})
    with pytest.raises(ValueError):
        hhd_resources.build(tmp_path, tmp_path / 'out')
    assert not (tmp_path / 'out').exists()


def test_missing_file(tmp_path):
    fill(tmp_path)
    (tmp_path / 'hhd_catalog_hang.arc').unlink()
    with pytest.raises(ValueError):
        hhd_resources.build(tmp_path, tmp_path / 'out')
