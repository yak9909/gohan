#!/usr/bin/env python3
"""assets/sfx の WAV（モノラル・16 ビット）を BCWAV（PCM16）にし、C++ の配列のヘッダーにする。

BCWAV の形は 3DS の音の形式（CTRPF 同梱の libcwav が読む物）。PCM16・1 チャンネル・ループなし。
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
INFO_SIZE = 0x40
SAMPLES_OFFSET = 0x18  # DATA の中身の先頭からの標本の位置（0x20 境界にそろえる）
PCM16 = 1


def align(value: int, unit: int) -> int:
    return (value + unit - 1) // unit * unit


def bcwav(samples: bytes, rate: int) -> bytes:
    """PCM16・モノラルの標本から BCWAV を作る。"""
    count = len(samples) // 2
    data_size = align(8 + SAMPLES_OFFSET + len(samples), 0x20)
    data_offset = HEADER_SIZE + INFO_SIZE
    total = data_offset + data_size
    header = struct.pack('<4sHHIIHH', b'CWAV', 0xFEFF, HEADER_SIZE, 0x02010000, total, 2, 0)
    header += struct.pack('<HHII', 0x7000, 0, HEADER_SIZE, INFO_SIZE)
    header += struct.pack('<HHII', 0x7001, 0, data_offset, data_size)
    header = header.ljust(HEADER_SIZE, b'\0')
    # INFO: 形式・ループ・標本の速さ・ループの始めと終わり（終わり = 標本の数）、チャンネルの表（1 件）。
    info = struct.pack('<4sIBBHIIII', b'INFO', INFO_SIZE, PCM16, 0, 0, rate, 0, count, 0)
    info += struct.pack('<I', 1) + struct.pack('<HHI', 0x7100, 0, 0x0C)  # 表の数の位置から 0x0C 先
    info += struct.pack('<HHI', 0x1F00, 0, SAMPLES_OFFSET)              # 標本（DATA の中身から）
    info += struct.pack('<HHI', 0, 0, 0xFFFFFFFF) + struct.pack('<I', 0)  # ADPCM の情報なし
    info = info.ljust(INFO_SIZE, b'\0')
    data = struct.pack('<4sI', b'DATA', data_size) + b'\0' * SAMPLES_OFFSET + samples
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
