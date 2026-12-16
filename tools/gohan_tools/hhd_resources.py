"""ハッピーホームデザイナーの部品を組み直した手元の資源を、検査して SD 用の階層へ写す。"""
from pathlib import Path
import hashlib
import struct

# 名前 → 上限（バイト）。実行時に読む側の上限と揃える。
FILES = {'hhd_decorate.arc': 0x10000}


def validate(name: str, data: bytes) -> None:
    if not 28 <= len(data) <= FILES[name]:
        raise ValueError(f'{name}: 大きさが範囲外です（{len(data)} B）')
    magic, order, _, _, size = struct.unpack_from('<4sHHII', data)
    if magic != b'darc' or order != 0xFEFF or size != len(data):
        raise ValueError(f'{name}: DARC ではないか、大きさが見出しと違います')


def build(source: Path, output: Path) -> list[dict]:
    """全部の検査が通ってから書く。収録しない物なので、控えにはハッシュだけを残す。"""
    blobs = {}
    for name in FILES:
        path = source / name
        if not path.is_file():
            raise ValueError(f'{path} がありません')
        blobs[name] = path.read_bytes()
        validate(name, blobs[name])
    rows = []
    output.mkdir(parents=True, exist_ok=True)
    for name, data in blobs.items():
        (output / name).write_bytes(data)
        digest = hashlib.sha256(data).hexdigest()
        rows.append({'input': name, 'input_sha256': digest, 'output': name, 'output_sha256': digest})
    return rows


def remove(output: Path) -> None:
    for name in FILES:
        (output / name).unlink(missing_ok=True)
