import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools'))
from gohan_tools import darc, hhd_resources


def test_copies_valid_arc(tmp_path):
    data = darc.pack({'blyt/a.bclyt': b'abc'})
    (tmp_path / 'hhd_decorate.arc').write_bytes(data)
    rows = hhd_resources.build(tmp_path, tmp_path / 'out')
    assert (tmp_path / 'out/hhd_decorate.arc').read_bytes() == data
    assert rows[0]['input_sha256'] == rows[0]['output_sha256']
    hhd_resources.remove(tmp_path / 'out')
    assert not (tmp_path / 'out/hhd_decorate.arc').exists()


@pytest.mark.parametrize('data', [b'', b'darc', b'x' * 64, darc.pack({'a': b'1'}) + b'0',
                                  darc.pack({'a': bytes(0x10000)})])
def test_rejects_bad_arc_without_writing(tmp_path, data):
    (tmp_path / 'hhd_decorate.arc').write_bytes(data)
    with pytest.raises(ValueError):
        hhd_resources.build(tmp_path, tmp_path / 'out')
    assert not (tmp_path / 'out').exists()


def test_missing_arc(tmp_path):
    with pytest.raises(ValueError):
        hhd_resources.build(tmp_path, tmp_path / 'out')
