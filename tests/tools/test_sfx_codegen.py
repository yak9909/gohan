"""効果音の BCWAV の生成（tools/gohan_tools/codegen/sfx.py）を、CTRPF 同梱の libcwav が読む形で確かめる。"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/gohan_tools/codegen'))
import sfx  # noqa: E402


def parse(blob: bytes) -> dict:
    """libcwav の cwav_initialize・cwav_parseInfoBlock と同じ検査で読む。"""
    magic, bom, header_size, version, size, blocks = struct.unpack_from('<4sHHIIH', blob, 0)
    assert (magic, bom, header_size, version, blocks) == (b'CWAV', 0xFEFF, 0x40, 0x02010000, 2)
    assert size == len(blob)
    info_type, _, info_offset, info_size = struct.unpack_from('<HHII', blob, 0x14)
    data_type, _, data_offset, data_size = struct.unpack_from('<HHII', blob, 0x20)
    assert (info_type, data_type) == (0x7000, 0x7001)
    assert blob[info_offset:info_offset + 4] == b'INFO'
    assert struct.unpack_from('<I', blob, info_offset + 4)[0] == info_size
    encoding, looped, _, rate, loop_start, loop_end, _ = struct.unpack_from('<BBHIIII', blob, info_offset + 8)
    count_at = info_offset + 0x1C
    (channels,) = struct.unpack_from('<I', blob, count_at)
    ref_type, _, ref_offset = struct.unpack_from('<HHI', blob, count_at + 4)
    assert ref_type == 0x7100
    channel = count_at + ref_offset
    sample_type, _, sample_offset = struct.unpack_from('<HHI', blob, channel)
    assert sample_type == 0x1F00
    assert blob[data_offset:data_offset + 4] == b'DATA' and struct.unpack_from('<I', blob, data_offset + 4)[0] == data_size
    start = data_offset + 8 + sample_offset
    return dict(encoding=encoding, looped=looped, rate=rate, loop_start=loop_start, loop_end=loop_end,
                channels=channels, start=start, data_end=data_offset + data_size)


def test_bcwav_layout_matches_libcwav():
    samples = struct.pack('<5h', 0, 1000, -1000, 32767, -32768)
    blob = sfx.bcwav(samples, 32000)
    info = parse(blob)
    assert info['encoding'] == 1 and not info['looped'] and info['rate'] == 32000
    assert info['loop_start'] == 0 and info['loop_end'] == 5 and info['channels'] == 1
    assert info['start'] % 0x20 == 0
    assert blob[info['start']:info['start'] + len(samples)] == samples
    assert info['start'] + len(samples) <= info['data_end'] == len(blob)


def test_every_asset_is_mono_16bit_and_converts():
    for files in sfx.SOUNDS.values():
        for name in files:
            samples, rate = sfx.read_wav(ROOT / 'assets/sfx' / f'{name}.wav')
            assert rate == 32000 and samples
            assert parse(sfx.bcwav(samples, rate))['loop_end'] == len(samples) // 2


def test_header_lists_every_sound(tmp_path):
    out = tmp_path / 'sfx_data.hpp'
    sfx.generate(ROOT / 'assets/sfx', out)
    text = out.read_text(encoding='utf-8')
    for name in sfx.SOUNDS:
        assert f'    {name},' in text and f'k{name}Clips' in text
    assert (ROOT / 'assets/sfx/CREDITS.md').is_file()
