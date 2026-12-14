"""Генерация коротких PCM WAV звуков для демо VITRAGE.

Запуск из любой папки:
    python utils/vitrage/gen_sounds.py [папка_вывода]
"""

from __future__ import annotations

import math
import random
import struct
import sys
import wave
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[2]
OUT = Path(sys.argv[1]) if len(sys.argv) > 1 else PROJECT / "assets" / "vitrage" / "sounds"
OUT.mkdir(parents=True, exist_ok=True)

RATE = 22050
random.seed(2026)


def write_wav(name: str, samples) -> None:
    clipped = [max(-32767, min(32767, int(value))) for value in samples]
    with wave.open(str(OUT / name), "wb") as handle:
        handle.setnchannels(1)
        handle.setsampwidth(2)
        handle.setframerate(RATE)
        handle.writeframes(struct.pack("<" + "h" * len(clipped), *clipped))


def tone(f0: float, f1: float, duration: float, volume: float = 0.35,
         decay: float = 1.4, vibrato: float = 0.0) -> list[float]:
    count = max(1, int(RATE * duration))
    phase = 0.0
    result = []
    for index in range(count):
        t = index / max(1, count - 1)
        frequency = f0 + (f1 - f0) * t
        if vibrato:
            frequency *= 1.0 + vibrato * math.sin(2.0 * math.pi * 18.0 * t)
        phase += 2.0 * math.pi * frequency / RATE
        envelope = (1.0 - t) ** decay
        attack = min(1.0, index / max(1, int(RATE * 0.004)))
        result.append(32767.0 * volume * envelope * attack * math.sin(phase))
    return result


def bell(frequency: float, duration: float, volume: float = 0.3) -> list[float]:
    count = max(1, int(RATE * duration))
    result = []
    for index in range(count):
        t = index / max(1, count - 1)
        envelope = (1.0 - t) ** 2.2
        attack = min(1.0, index / max(1, int(RATE * 0.003)))
        value = (math.sin(2.0 * math.pi * frequency * index / RATE)
                 + 0.35 * math.sin(2.0 * math.pi * frequency * 2.01 * index / RATE)
                 + 0.18 * math.sin(2.0 * math.pi * frequency * 3.0 * index / RATE))
        result.append(32767.0 * volume * envelope * attack * value / 1.5)
    return result


def noise_burst(duration: float, volume: float = 0.3, decay: float = 2.0,
                lowpass: float = 0.35) -> list[float]:
    count = max(1, int(RATE * duration))
    result = []
    previous = 0.0
    for index in range(count):
        t = index / max(1, count - 1)
        previous = previous * (1.0 - lowpass) + random.uniform(-1.0, 1.0) * lowpass
        envelope = (1.0 - t) ** decay
        result.append(32767.0 * volume * envelope * previous)
    return result


def mix(*tracks) -> list[float]:
    length = max(len(track) for track in tracks)
    result = [0.0] * length
    for track in tracks:
        for index, value in enumerate(track):
            result[index] += value
    return result


def sequence(notes, volume: float = 0.3, decay: float = 1.1) -> list[float]:
    result: list[float] = []
    for frequency, duration in notes:
        result.extend(tone(frequency, frequency * 1.02, duration, volume=volume, decay=decay))
    return result


def chord(frequencies, duration: float, volume: float = 0.18) -> list[float]:
    return mix(*(tone(frequency, frequency * 1.01, duration, volume=volume, decay=1.4)
                 for frequency in frequencies))


write_wav("paddle.wav", mix(tone(190, 280, 0.09, volume=0.34, decay=1.8),
                            noise_burst(0.05, 0.12, 2.5, 0.5)))
write_wav("block_hit.wav", mix(tone(880, 660, 0.08, volume=0.24, decay=2.2),
                               noise_burst(0.06, 0.1, 3.0, 0.7)))
write_wav("block_break.wav", mix(bell(1046, 0.2, 0.28), bell(1480, 0.24, 0.16),
                                 noise_burst(0.18, 0.18, 2.4, 0.7)))
write_wav("explode.wav", mix(tone(170, 42, 0.42, volume=0.5, decay=1.5),
                             noise_burst(0.4, 0.42, 1.6, 0.32)))
write_wav("laser.wav", mix(tone(1250, 360, 0.11, volume=0.22, decay=2.2, vibrato=0.04),
                           noise_burst(0.05, 0.08, 3.0, 0.8)))
write_wav("drop.wav", bell(784, 0.16, 0.22))
write_wav("powerup.wav", mix(sequence([(523, 0.07), (659, 0.07), (784, 0.07), (1047, 0.16)], 0.26),
                             chord((261, 392), 0.30, 0.08)))
write_wav("ball_lost.wav", mix(tone(420, 120, 0.42, volume=0.34, decay=1.3),
                               noise_burst(0.2, 0.12, 2.0, 0.3)))
write_wav("shield.wav", mix(tone(260, 920, 0.2, volume=0.3, decay=1.5, vibrato=0.03),
                            bell(1320, 0.18, 0.14)))
write_wav("level_clear.wav", sequence([(523, 0.1), (659, 0.1), (784, 0.1), (1047, 0.22),
                                       (1319, 0.34)], volume=0.28))
write_wav("level_fail.wav", sequence([(392, 0.16), (330, 0.16), (262, 0.2), (175, 0.38)],
                                     volume=0.3, decay=0.9))
write_wav("victory.wav", mix(sequence([(523, 0.1), (659, 0.1), (784, 0.1), (1047, 0.16),
                                       (1319, 0.16), (1568, 0.4)], volume=0.28),
                             chord((261, 392, 523), 0.5, 0.1)))
write_wav("ui_click.wav", mix(tone(720, 940, 0.045, volume=0.2, decay=2.5),
                              noise_burst(0.025, 0.07, 3.0, 0.7)))

print("Generated vitrage sounds:", sorted(path.name for path in OUT.iterdir()))
