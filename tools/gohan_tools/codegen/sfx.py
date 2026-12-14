#!/usr/bin/env python3
"""assets/sfx の WAV（モノラル・16 ビット）を BCWAV（IMA ADPCM）にし、C++ の配列のヘッダーにする。

BCWAV の形は 3DS の音の形式（CTRPF 同梱の libcwav が読む物）。1 チャンネル・ループなし。
IMA ADPCM は PCM16 の 4 分の 1 の大きさで、CSND（CTRPF の直接の再生）がそのまま鳴らす。
"""
from __future__ import annotations

import argparse
import struct
import wave
from pathlib import Path

# 生成する音（名前 → assets/sfx のファイルの並び）。同じ名前の複数は鳴らすたびに選ぶ変わり種。
SOUNDS = {
    'ClickDown': ['click_down_0', 'click_down_1'],
    'ClickUp': ['click_up_0', 'click_up_1'],
    'Wheel': ['wheel_0', 'wheel_1'],
    'Place': ['place'],
    'SlideSoft': ['slide_soft'],
    'SlideHard': ['slide_hard'],
}

HEADER_SIZE = 0x40
INFO_SIZE = 0x60
SAMPLES_OFFSET = 0x18  # DATA の中身の先頭からの標本の位置（0x20 境界にそろえる）
IMA_ADPCM = 3
CHANNEL_INFO_SIZE = 0x14  # 標本の参照・ADPCM の情報の参照・予約

# IMA ADPCM の量子化の幅と、符号ごとの幅の番号の増減（標準の表）。
STEPS = [
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
    107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
    4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
    22385, 24623, 27086, 29794, 32767,
]
INDEX_DELTA = [-1, -1, -1, -1, 2, 4, 6, 8]
# 3DS の音の部品は予測値を ±0x7FFF に収める。
PREDICTOR_LIMIT = 0x7FFF


def align(value: int, unit: int) -> int:
    return (value + unit - 1) // unit * unit


def ima_step(predictor: int, index: int, nibble: int) -> tuple[int, int]:
    """符号 1 つを復号した後の予測値と幅の番号（再生側と同じ式）。"""
    step = STEPS[index]
    diff = step >> 3
    if nibble & 1:
        diff += step >> 2
    if nibble & 2:
        diff += step >> 1
    if nibble & 4:
        diff += step
    predictor = predictor - diff if nibble & 8 else predictor + diff
    predictor = max(-PREDICTOR_LIMIT, min(PREDICTOR_LIMIT, predictor))
    index = max(0, min(len(STEPS) - 1, index + INDEX_DELTA[nibble & 7]))
    return predictor, index


def ima_encode(values: list[int], predictor: int, index: int) -> tuple[list[int], int]:
    """標本を符号（4 ビット）の並びにする。戻り値は符号と、復号との二乗誤差の和。"""
    nibbles = []
    error = 0
    for value in values:
        step = STEPS[index]
        diff = value - predictor
        nibble = 8 if diff < 0 else 0
        diff = abs(diff)
        for bit, scale in ((4, step), (2, step >> 1), (1, step >> 2)):
            if diff >= scale:
                nibble |= bit
                diff -= scale
        predictor, index = ima_step(predictor, index, nibble)
        error += (value - predictor) ** 2
        nibbles.append(nibble)
    return nibbles, error


def ima_adpcm(samples: bytes) -> tuple[bytes, int, int, int]:
    """PCM16 の標本を IMA ADPCM（下位の 4 ビットが先）にする。戻り値は（符号のバイト列, 標本の数, 予測値, 幅の番号）。

    予測値は最初の標本。幅の番号は、頭の 64 標本の誤差が最も小さい物を選ぶ（立ち上がりの鈍りを防ぐ）。
    標本の数は偶数にそろえる（最後は 0 を足す）。
    """
    values = list(struct.unpack(f'<{len(samples) // 2}h', samples))
    if len(values) % 2:
        values.append(0)
    predictor = max(-PREDICTOR_LIMIT, min(PREDICTOR_LIMIT, values[0]))
    index = min(range(len(STEPS)), key=lambda i: ima_encode(values[:64], predictor, i)[1])
    nibbles, _ = ima_encode(values, predictor, index)
    packed = bytes(nibbles[i] | nibbles[i + 1] << 4 for i in range(0, len(nibbles), 2))
    return packed, len(values), predictor, index


def ima_decode(packed: bytes, count: int, predictor: int, index: int) -> list[int]:
    """ima_adpcm の逆（試験用）。"""
    out = []
    for i in range(count):
        nibble = packed[i // 2] >> (4 * (i % 2)) & 0xF
        predictor, index = ima_step(predictor, index, nibble)
        out.append(predictor)
    return out


def bcwav(samples: bytes, rate: int) -> bytes:
    """PCM16・モノラルの標本から IMA ADPCM の BCWAV を作る。"""
    packed, count, predictor, index = ima_adpcm(samples)
    data_size = align(8 + SAMPLES_OFFSET + len(packed), 0x20)
    data_offset = HEADER_SIZE + INFO_SIZE
    total = data_offset + data_size
    header = struct.pack('<4sHHIIHH', b'CWAV', 0xFEFF, HEADER_SIZE, 0x02010000, total, 2, 0)
    header += struct.pack('<HHII', 0x7000, 0, HEADER_SIZE, INFO_SIZE)
    header += struct.pack('<HHII', 0x7001, 0, data_offset, data_size)
    header = header.ljust(HEADER_SIZE, b'\0')
    # INFO: 形式・ループ・標本の速さ・ループの始めと終わり（終わり = 標本の数）、チャンネルの表（1 件）。
    info = struct.pack('<4sIBBHIIII', b'INFO', INFO_SIZE, IMA_ADPCM, 0, 0, rate, 0, count, 0)
    info += struct.pack('<I', 1) + struct.pack('<HHI', 0x7100, 0, 0x0C)  # 表の数の位置から 0x0C 先
    info += struct.pack('<HHI', 0x1F00, 0, SAMPLES_OFFSET)              # 標本（DATA の中身から）
    # ADPCM の情報（チャンネルの情報の先頭から）: 始めの予測値と幅の番号、ループの始めの同じ物。
    info += struct.pack('<HHI', 0x0301, 0, CHANNEL_INFO_SIZE) + struct.pack('<I', 0)
    context = struct.pack('<HBB', predictor & 0xFFFF, index, 0)
    info += context + context
    info = info.ljust(INFO_SIZE, b'\0')
    assert len(info) == INFO_SIZE
    data = struct.pack('<4sI', b'DATA', data_size) + b'\0' * SAMPLES_OFFSET + packed
    data = data.ljust(data_size, b'\0')
    out = header + info + data
    assert len(out) == total
    return out


def read_wav(path: Path) -> tuple[bytes, int]:
    with wave.open(str(path), 'rb') as w:
        if w.getnchannels() != 1 or w.getsampwidth() != 2:
            raise ValueError(f'{path}: モノラル・16 ビットの WAV にしてください')
        return w.readframes(w.getnframes()), w.getframerate()


def generate(source: Path, out: Path) -> None:
    lines = ['// 生成物（tools/gohan_tools/codegen/sfx.py）。assets/sfx の WAV を BCWAV にした物。出典は assets/sfx/CREDITS.md。',
             '#pragma once', '#include <cstddef>', '#include <cstdint>', '', 'namespace gohan::ui::sfx::data {',
             'enum class Sound : unsigned {']
    lines += [f'    {name},' for name in SOUNDS] + ['    Count', '};', 'struct Clip { const std::uint8_t *bytes; std::size_t size; };']
    tables = []
    for name, files in SOUNDS.items():
        refs = []
        for file in files:
            samples, rate = read_wav(source / f'{file}.wav')
            blob = bcwav(samples, rate)
            ident = 'k' + ''.join(part.capitalize() for part in file.split('_'))
            body = ', '.join(str(b) for b in blob)
            lines.append(f'alignas(32) inline constexpr std::uint8_t {ident}[{len(blob)}] = {{{body}}};')
            refs.append(f'{{{ident}, sizeof({ident})}}')
        tables.append(f'inline constexpr Clip k{name}Clips[] = {{{", ".join(refs)}}};')
    lines += tables
    lines.append('struct Variants { const Clip *clips; std::size_t count; };')
    lines.append('inline constexpr Variants kSounds[] = {')
    lines += [f'    {{k{name}Clips, sizeof(k{name}Clips) / sizeof(Clip)}},' for name in SOUNDS]
    lines += ['};', '} // namespace gohan::ui::sfx::data', '']
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text('\n'.join(lines), encoding='utf-8')


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, default=Path('assets/sfx'))
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args(argv)
    generate(args.source, args.output)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
