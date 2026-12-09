"""CC0 の録音から効果音を切り出し、32 kHz・モノラル・16 ビットの WAV にする（出典は assets/sfx/CREDITS.md）。

使い方: python tools/sfx_cut.py <録音のフォルダ> assets/sfx
録音のフォルダには Freesound のプレビュー（<ID>_<作者ID>.ogg）を置く。ffmpeg が要る（FFMPEG で場所を変えられる）。
"""
import os
import subprocess, sys, wave
from pathlib import Path
import numpy as np

FFMPEG = os.environ.get("FFMPEG", "ffmpeg")
RATE = 32000

# (出力名, 録音, 始まり秒, 長さ秒, 入りのフェード ms, 終わりのフェード ms, 揃える先: peak か rms, 値, 低い音を削る Hz, 立ち上がりに合わせるか)
CUTS = [
    ("click_down_0", "208204_1900515.ogg", 0.110, 0.075, 0, 25, "peak", 0.70, 60, True),
    ("click_up_0", "208204_1900515.ogg", 0.220, 0.070, 0, 25, "peak", 0.55, 60, True),
    ("click_down_1", "208204_1900515.ogg", 3.202, 0.075, 0, 25, "peak", 0.70, 60, True),
    ("click_up_1", "208204_1900515.ogg", 3.326, 0.070, 0, 25, "peak", 0.55, 60, True),
    ("wheel_0", "244651_3604538.ogg", 11.792, 0.020, 0, 8, "peak", 0.60, 200, True),
    ("wheel_1", "244651_3604538.ogg", 13.560, 0.020, 0, 8, "peak", 0.60, 200, True),
    ("place", "673709_13036953.ogg", 42.826, 0.120, 0, 40, "peak", 0.60, 60, True),
    ("slide_soft", "673709_13036953.ogg", 58.20, 0.300, 30, 30, "rms", 0.12, 120, False),
    ("slide_hard", "474801_10005243.ogg", 6.90, 0.300, 30, 30, "rms", 0.12, 120, False),
]


def load(path, highpass):
    raw = subprocess.run([FFMPEG, "-v", "error", "-i", str(path), "-ac", "1", "-ar", str(RATE),
                          "-af", f"highpass=f={highpass},highpass=f={highpass}", "-f", "f32le", "-"],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, dtype=np.float32).astype(np.float64)


def main(src, dst):
    dst.mkdir(parents=True, exist_ok=True)
    cache = {}
    for name, file, start, length, fade_in, fade_out, mode, target, highpass, align in CUTS:
        x = cache.setdefault((file, highpass), load(src / file, highpass))
        a = int(start * RATE)
        if align:
            # 探す範囲（指定の 40 ms 先まで）の最大の 45% を初めて越える所の 1 ms 前から切る
            look = np.abs(x[a:a + int(0.04 * RATE)])
            a += max(0, int(np.argmax(look > look.max() * 0.45)) - RATE // 1000)
        y = x[a:a + int(length * RATE)].copy()
        y -= y.mean()
        n_in, n_out = int(RATE * fade_in / 1000), int(RATE * fade_out / 1000)
        if n_in: y[:n_in] *= np.linspace(0, 1, n_in)
        if n_out: y[-n_out:] *= np.linspace(1, 0, n_out) ** 2
        level = np.abs(y).max() if mode == "peak" else np.sqrt((y * y).mean())
        y *= target / max(level, 1e-9)
        y = np.clip(y, -0.98, 0.98)
        pcm = (y * 32767).astype("<i2")
        with wave.open(str(dst / f"{name}.wav"), "wb") as w:
            w.setnchannels(1); w.setsampwidth(2); w.setframerate(RATE); w.writeframes(pcm.tobytes())
        print(f"{name}: {len(pcm)} 標本 ({len(pcm) / RATE * 1000:.0f} ms) 最大 {np.abs(y).max():.2f}")


if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]))
