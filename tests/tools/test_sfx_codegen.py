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
    # IMA ADPCM の情報: libcwav はチャンネルの情報の先頭（&samples）から offset 先を読む（型 0x301）。
    adpcm_type, _, adpcm_offset = struct.unpack_from('<HHI', blob, channel + 8)
    assert adpcm_type == 0x0301
    predictor, index, _ = struct.unpack_from('<hBB', blob, channel + adpcm_offset)
    assert struct.unpack_from('<hBB', blob, channel + adpcm_offset + 4)[:2] == (predictor, index)
    assert channel + adpcm_offset + 8 <= info_offset + info_size
    assert blob[data_offset:data_offset + 4] == b'DATA' and struct.unpack_from('<I', blob, data_offset + 4)[0] == data_size
    start = data_offset + 8 + sample_offset
    return dict(encoding=encoding, looped=looped, rate=rate, loop_start=loop_start, loop_end=loop_end,
                channels=channels, start=start, data_end=data_offset + data_size, predictor=predictor, index=index)


def decoded(blob: bytes) -> list[int]:
    info = parse(blob)
    packed = blob[info['start']:info['start'] + info['loop_end'] // 2]
    return sfx.ima_decode(packed, info['loop_end'], info['predictor'], info['index'])


def test_bcwav_layout_matches_libcwav():
    samples = struct.pack('<5h', 0, 1000, -1000, 32767, -32768)
    blob = sfx.bcwav(samples, 32000)
    info = parse(blob)
    assert info['encoding'] == 3 and not info['looped'] and info['rate'] == 32000
    # 標本の数は偶数にそろえる（libcwav は LoopEnd / 2 バイトを鳴らす）。
    assert info['loop_start'] == 0 and info['loop_end'] == 6 and info['channels'] == 1
    assert info['start'] % 0x20 == 0
    assert info['start'] + 3 <= info['data_end'] == len(blob)


def test_ima_adpcm_follows_the_signal():
    # 減衰する正弦波（効果音に近い形）を符号化して戻すと、元に近い。
    import math
    values = [int(20000 * math.exp(-n / 800) * math.sin(n * 0.07)) for n in range(4000)]
    out = decoded(sfx.bcwav(struct.pack(f'<{len(values)}h', *values), 32000))
    signal = sum(v * v for v in values)
    noise = sum((a - b) ** 2 for a, b in zip(values, out))
    assert 10 * math.log10(signal / noise) > 25


def test_every_asset_is_mono_16bit_and_converts():
    for files in sfx.SOUNDS.values():
        for name in files:
            samples, rate = sfx.read_wav(ROOT / 'assets/sfx' / f'{name}.wav')
            assert rate == 32000 and samples
            blob = sfx.bcwav(samples, rate)
            count = len(samples) // 2
            assert parse(blob)['loop_end'] == count + count % 2
            # 大きさは PCM16 のおよそ 4 分の 1。
            assert len(blob) < len(samples) // 4 + 0x200


def test_header_lists_every_sound(tmp_path):
    out = tmp_path / 'sfx_data.hpp'
    sfx.generate(ROOT / 'assets/sfx', out)
    text = out.read_text(encoding='utf-8')
    for name in sfx.SOUNDS:
        assert f'    {name},' in text and f'k{name}Clips' in text
    assert (ROOT / 'assets/sfx/CREDITS.md').is_file()
