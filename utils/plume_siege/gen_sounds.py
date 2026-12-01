"""Генерация коротких PCM WAV звуков для демо plume_siege.

Запуск: python utils/plume_siege/gen_sounds.py [папка_вывода]
"""

import math
import random
import struct
import sys
import wave
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[2]
OUT = Path(sys.argv[1]) if len(sys.argv) > 1 else PROJECT / "assets" / "plume_siege" / "sounds"
OUT.mkdir(parents=True, exist_ok=True)

RATE = 22050
random.seed(42)


def write_wav(name: str, samples) -> None:
    clipped = [max(-32767, min(32767, int(v))) for v in samples]
    with wave.open(str(OUT / name), "wb") as handle:
        handle.setnchannels(1)
        handle.setsampwidth(2)
        handle.setframerate(RATE)
        handle.writeframes(struct.pack("<" + "h" * len(clipped), *clipped))


def sine_sweep(f0: float, f1: float, duration: float, volume: float = 0.4, decay: float = 1.4):
    count = int(RATE * duration)
    phase = 0.0
    out = []
    for i in range(count):
        t = i / max(1, count - 1)
        freq = f0 + (f1 - f0) * t
        phase += 2.0 * math.pi * freq / RATE
        env = (1.0 - t) ** decay
        out.append(32767.0 * volume * env * math.sin(phase))
    return out


def noise_burst(duration: float, volume: float = 0.35, decay: float = 2.0, lowpass: float = 0.35):
    count = int(RATE * duration)
    out = []
    prev = 0.0
    for i in range(count):
        t = i / max(1, count - 1)
        prev = prev * (1.0 - lowpass) + random.uniform(-1.0, 1.0) * lowpass
        env = (1.0 - t) ** decay
        out.append(32767.0 * volume * env * prev)
    return out


def mix(*tracks):
    length = max(len(t) for t in tracks)
    res = [0.0] * length
    for t in tracks:
        for i, v in enumerate(t):
            res[i] += v
    return res


def seq(notes):
    res = []
    for f, d in notes:
        res.extend(sine_sweep(f, f * 1.02, d, volume=0.35, decay=0.7))
    return res


write_wav("stretch.wav", sine_sweep(190, 260, 0.08, volume=0.22, decay=1.2))
write_wav("launch.wav", mix(sine_sweep(240, 680, 0.16, volume=0.36, decay=1.3), noise_burst(0.12, 0.16, 2.0, 0.5)))
write_wav("ability_dash.wav", mix(sine_sweep(420, 1080, 0.15, volume=0.35, decay=1.2), noise_burst(0.14, 0.18, 1.8, 0.6)))
write_wav("ability_slam.wav", mix(sine_sweep(340, 85, 0.22, volume=0.45, decay=1.5), noise_burst(0.18, 0.28, 2.2, 0.3)))
write_wav("hit_wood.wav", mix(sine_sweep(210, 95, 0.09, volume=0.32, decay=2.4), noise_burst(0.08, 0.25, 2.5, 0.45)))
write_wav("hit_ice.wav", mix(sine_sweep(1120, 680, 0.11, volume=0.28, decay=2.0), noise_burst(0.09, 0.22, 2.8, 0.7)))
write_wav("hit_stone.wav", mix(sine_sweep(145, 58, 0.11, volume=0.38, decay=2.2), noise_burst(0.09, 0.25, 2.5, 0.25)))
write_wav("blast.wav", mix(sine_sweep(160, 38, 0.36, volume=0.55, decay=1.4), noise_burst(0.35, 0.50, 1.5, 0.35)))
write_wav("target_down.wav", seq([(520, 0.06), (760, 0.10)]))
write_wav("victory.wav", seq([(523, 0.10), (659, 0.10), (784, 0.10), (1047, 0.22)]))
write_wav("defeat.wav", seq([(392, 0.12), (330, 0.14), (247, 0.24)]))

print("Generated plume_siege sounds:", sorted(p.name for p in OUT.iterdir()))
