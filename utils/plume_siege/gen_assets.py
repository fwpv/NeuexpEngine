"""Генерация графических ассетов и карты уровня для демо plume_siege.

Запуск из любой папки:
python utils/plume_siege/gen_assets.py [папка_вывода]
"""

import math
import sys
from pathlib import Path
from PIL import Image, ImageDraw

PROJECT = Path(__file__).resolve().parents[2]
OUT = Path(sys.argv[1]) if len(sys.argv) > 1 else PROJECT / "assets" / "plume_siege"
OUT.mkdir(parents=True, exist_ok=True)


def write_text(path: Path, text: str) -> None:
    with open(path, "w", encoding="utf-8", newline="\n") as handle:
        handle.write(text)


def write_atlas(filename: str, entries) -> None:
    lines = [f"{name} {x} {y} {w} {h}" for name, (x, y, w, h) in entries]
    write_text(OUT / filename, "\n".join(lines) + "\n")


def build_sky() -> None:
    img = Image.new("RGBA", (16, 256))
    draw = ImageDraw.Draw(img)
    top = (42, 108, 198)
    mid = (118, 184, 240)
    bot = (212, 238, 255)
    for y in range(256):
        t = y / 255.0
        if t < 0.55:
            k = t / 0.55
            c = tuple(int(top[i] + (mid[i] - top[i]) * k) for i in range(3))
        else:
            k = (t - 0.55) / 0.45
            c = tuple(int(mid[i] + (bot[i] - mid[i]) * k) for i in range(3))
        draw.line([(0, y), (15, y)], fill=c + (255,))
    img.save(OUT / "sky.png")


def build_hills() -> None:
    """Бесшовные по горизонтали горы и холмы: левый и правый край совпадают по высоте."""
    img = Image.new("RGBA", (512, 160), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    # Дальние горы (бесшовный контур: y(0) == y(512) == 88)
    far_poly = [
        (0, 160), (0, 88), (68, 42), (144, 78), (236, 26),
        (332, 74), (424, 38), (512, 88), (512, 160),
    ]
    draw.polygon(far_poly, fill=(116, 162, 196, 200))
    # Снежные вершины дальних гор
    for peak_x, peak_y, left_x, left_y, right_x, right_y in [
        (68, 42, 46, 57, 90, 56),
        (236, 26, 208, 44, 266, 42),
        (424, 38, 396, 56, 452, 54),
    ]:
        draw.polygon([(peak_x, peak_y), (left_x, left_y), (right_x, right_y)], fill=(230, 242, 252, 185))
    # Ближние холмы (периодическая синусоида — края в x=0 и x=512 абсолютно идентичны)
    near_poly = [(0, 160)]
    for x in range(513):
        t = (x / 512.0) * 2.0 * math.pi
        y = 104.0 - 24.0 * math.cos(t) - 10.0 * math.sin(2.0 * t)
        near_poly.append((x, int(round(y))))
    near_poly.append((512, 160))
    draw.polygon(near_poly, fill=(74, 152, 92, 255))
    highlight_poly = [(0, 160)]
    for x in range(513):
        t = (x / 512.0) * 2.0 * math.pi
        y = 114.0 - 20.0 * math.cos(t) - 8.0 * math.sin(2.0 * t)
        highlight_poly.append((x, int(round(y))))
    highlight_poly.append((512, 160))
    draw.polygon(highlight_poly, fill=(88, 170, 102, 255))
    img.save(OUT / "hills.png")


def build_clouds() -> None:
    sheet = Image.new("RGBA", (256, 64), (0, 0, 0, 0))
    for idx in range(2):
        tile = Image.new("RGBA", (128, 64), (0, 0, 0, 0))
        d = ImageDraw.Draw(tile)
        if idx == 0:
            blobs = [(34, 38, 22), (62, 30, 26), (92, 38, 20), (20, 44, 14)]
        else:
            blobs = [(36, 40, 18), (64, 28, 24), (88, 36, 18), (104, 44, 12)]
        for cx, cy, r in blobs:
            d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(246, 250, 255, 235))
            d.ellipse([cx - r, cy - r + 8, cx + r, cy + r], fill=(224, 236, 252, 235))
        sheet.paste(tile, (idx * 128, 0))
    sheet.save(OUT / "clouds.png")
    write_atlas("clouds.atlas", [("cloud.0", (0, 0, 128, 64)), ("cloud.1", (128, 0, 128, 64))])


def build_ground() -> None:
    img = Image.new("RGBA", (64, 64), (108, 72, 42, 255))
    d = ImageDraw.Draw(img)
    for y in range(64):
        for x in range(64):
            n = ((x * 13 + y * 29 + (x ^ y) * 7) % 13) - 6
            d.point((x, y), fill=(104 + n, 68 + n // 2, 40 + n // 3, 255))
    # Трава сверху
    d.rectangle([0, 0, 63, 13], fill=(76, 166, 72, 255))
    d.rectangle([0, 0, 63, 4], fill=(108, 202, 92, 255))
    for x in range(0, 64, 8):
        d.polygon([(x, 13), (x + 4, 19), (x + 7, 13)], fill=(76, 166, 72, 255))
    # Камни в почве
    for rx, ry, rw, rh in [(8, 28, 12, 7), (36, 36, 14, 8), (18, 48, 10, 6), (48, 22, 9, 6)]:
        d.ellipse([rx, ry, rx + rw, ry + rh], fill=(82, 54, 34, 255))
    img.save(OUT / "ground.png")


def draw_bevel_rect(draw: ImageDraw.ImageDraw, x: int, y: int, w: int, h: int, base, hi, lo, border) -> None:
    draw.rectangle([x, y, x + w - 1, y + h - 1], fill=base, outline=border)
    draw.line([(x + 1, y + 1), (x + w - 2, y + 1)], fill=hi)
    draw.line([(x + 1, y + 1), (x + 1, y + h - 2)], fill=hi)
    draw.line([(x + 1, y + h - 2), (x + w - 2, y + h - 2)], fill=lo)
    draw.line([(x + w - 2, y + 1), (x + w - 2, y + h - 2)], fill=lo)


def make_wood_tile(damaged: bool) -> Image.Image:
    """Квадратный паттерн 64x64 для бесшовного замощения деревянных балок."""
    img = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    base = (176, 118, 62, 255) if not damaged else (152, 94, 46, 255)
    hi = (206, 148, 86, 255)
    lo = (128, 82, 40, 255)
    d.rectangle([0, 0, 63, 63], fill=base)
    for y in (0, 16, 32, 48):
        d.line([(0, y), (63, y)], fill=lo, width=2)
        d.line([(0, y + 2), (63, y + 2)], fill=hi, width=1)
    for x in (14, 48):
        d.ellipse([x - 2, 7, x + 2, 11], fill=(90, 56, 26, 255))
        d.ellipse([x - 2, 39, x + 2, 43], fill=(90, 56, 26, 255))
    if damaged:
        d.line([(10, 6), (28, 28), (20, 44), (42, 58)], fill=(48, 24, 10, 255), width=3)
        d.line([(48, 10), (34, 28)], fill=(48, 24, 10, 255), width=2)
    return img


def make_ice_tile(damaged: bool) -> Image.Image:
    """Квадратный паттерн 64x64 для бесшовного замощения ледяных балок."""
    img = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    base = (146, 222, 248, 220) if not damaged else (178, 232, 250, 200)
    d.rectangle([0, 0, 63, 63], fill=base)
    d.polygon([(8, 63), (28, 0), (40, 0), (20, 63)], fill=(235, 252, 255, 145))
    d.polygon([(40, 63), (56, 0), (62, 0), (46, 63)], fill=(235, 252, 255, 115))
    if damaged:
        d.line([(10, 14), (28, 34), (18, 52)], fill=(255, 255, 255, 255), width=3)
        d.line([(28, 34), (52, 40)], fill=(255, 255, 255, 255), width=2)
        d.line([(46, 10), (30, 30)], fill=(86, 164, 204, 255), width=2)
    return img


def make_stone_tile(damaged: bool) -> Image.Image:
    """Квадратный паттерн 64x64 для бесшовного замощения каменных блоков."""
    img = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    base = (132, 138, 148, 255) if not damaged else (112, 118, 126, 255)
    hi = (164, 170, 180, 255)
    lo = (88, 94, 102, 255)
    d.rectangle([0, 0, 63, 63], fill=base)
    for y in (0, 32):
        d.line([(0, y), (63, y)], fill=lo, width=2)
        d.line([(0, y + 2), (63, y + 2)], fill=hi, width=1)
    for x, y0, y1 in [(0, 0, 31), (32, 0, 31), (16, 32, 63), (48, 32, 63)]:
        d.line([(x, y0), (x, y1)], fill=lo, width=2)
    if damaged:
        d.line([(14, 6), (26, 26), (18, 42), (38, 58)], fill=(42, 44, 48, 255), width=3)
        d.line([(26, 26), (52, 22)], fill=(42, 44, 48, 255), width=2)
    return img


def make_crate_tile(damaged: bool) -> Image.Image:
    img = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    base = (204, 134, 58, 255) if not damaged else (186, 98, 42, 255)
    hi = (238, 178, 96, 255)
    lo = (146, 86, 30, 255)
    border = (88, 48, 18, 255)
    draw_bevel_rect(d, 0, 0, 64, 64, base, hi, lo, border)
    # Железные уголки и крест
    d.line([(6, 6), (57, 57)], fill=lo, width=5)
    d.line([(57, 6), (6, 57)], fill=lo, width=5)
    d.rectangle([16, 16, 47, 47], fill=(224, 72, 48, 255), outline=(92, 26, 18, 255))
    d.ellipse([24, 24, 39, 39], fill=(252, 214, 74, 255))
    if damaged:
        d.line([(8, 24), (56, 36)], fill=(44, 20, 12, 255), width=3)
    return img


def build_blocks() -> None:
    """Отдельные бесшовные текстуры 64x64 для материалов (можно тайлить без искажения пропорций)
    плюс квадратный атлас для ящиков (44x44 -> 64x64)."""
    make_wood_tile(False).save(OUT / "wood_intact.png")
    make_wood_tile(True).save(OUT / "wood_cracked.png")
    make_ice_tile(False).save(OUT / "ice_intact.png")
    make_ice_tile(True).save(OUT / "ice_cracked.png")
    make_stone_tile(False).save(OUT / "stone_intact.png")
    make_stone_tile(True).save(OUT / "stone_cracked.png")
    make_crate_tile(False).save(OUT / "crate_intact.png")
    make_crate_tile(True).save(OUT / "crate_cracked.png")

    tiles = [
        ("wood_intact", make_wood_tile(False)),
        ("wood_cracked", make_wood_tile(True)),
        ("ice_intact", make_ice_tile(False)),
        ("ice_cracked", make_ice_tile(True)),
        ("stone_intact", make_stone_tile(False)),
        ("stone_cracked", make_stone_tile(True)),
        ("crate_intact", make_crate_tile(False)),
        ("crate_cracked", make_crate_tile(True)),
    ]
    sheet = Image.new("RGBA", (64 * len(tiles), 64), (0, 0, 0, 0))
    entries = []
    for idx, (name, tile) in enumerate(tiles):
        sheet.paste(tile, (idx * 64, 0))
        entries.append((name, (idx * 64, 0, 64, 64)))
    sheet.save(OUT / "blocks.png")
    write_atlas("blocks.atlas", entries)


def draw_wasp_striker(frame_kind: str) -> Image.Image:
    """Золотисто-оранжевый шершень-рывок (вид 1: быстрый бросок с ускорением)."""
    img = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    # Полупрозрачное верхнее крыло (взмах в полёте)
    if frame_kind == "flap":
        d.polygon([(24, 24), (8, 6), (26, 10), (34, 22)],
            fill=(196, 242, 255, 195), outline=(74, 146, 178, 230))
        d.polygon([(20, 26), (4, 16), (18, 18), (30, 26)],
            fill=(172, 228, 248, 170), outline=(74, 146, 178, 210))
    else:
        d.polygon([(26, 24), (8, 14), (24, 12), (34, 22)],
            fill=(196, 242, 255, 190), outline=(74, 146, 178, 225))
    # Жало сзади
    d.polygon([(4, 34), (14, 30), (14, 38)], fill=(54, 34, 24, 255))
    # Полосатое брюшко (овал с тёмными полосами)
    d.ellipse([10, 22, 38, 46], fill=(246, 178, 42, 255), outline=(88, 46, 16, 255), width=2)
    d.rectangle([16, 24, 20, 44], fill=(64, 36, 18, 255))
    d.rectangle([25, 23, 29, 45], fill=(64, 36, 18, 255))
    # Грудь и голова
    d.ellipse([32, 20, 52, 42], fill=(238, 124, 34, 255), outline=(88, 46, 16, 255), width=2)
    # Усики
    d.line([(46, 22), (54, 12)], fill=(64, 36, 18, 255), width=2)
    d.line([(49, 24), (59, 17)], fill=(64, 36, 18, 255), width=2)
    # Фасеточный глаз
    if frame_kind == "blink":
        d.line([(41, 29), (48, 29)], fill=(38, 20, 14, 255), width=3)
    else:
        d.ellipse([40, 24, 49, 34], fill=(255, 250, 220, 255), outline=(48, 26, 16, 255))
        d.ellipse([44, 27, 48, 31], fill=(32, 20, 16, 255))
        if frame_kind == "charge":
            d.line([(39, 22), (51, 25)], fill=(255, 76, 36, 255), width=3)
    # Лапки снизу
    d.line([(36, 41), (32, 50)], fill=(64, 36, 18, 255), width=2)
    d.line([(43, 41), (46, 50)], fill=(64, 36, 18, 255), width=2)
    return img


def draw_beetle_striker(frame_kind: str) -> Image.Image:
    """Сапфирово-бирюзовый бронежук-волчок (вид 2: летит дальше, способность — раскрутка по часовой стрелке)."""
    img = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    # Вихревая аура в кадре способности
    if frame_kind == "charge":
        d.arc([3, 3, 61, 61], start=20, end=155, fill=(116, 244, 255, 235), width=4)
        d.arc([3, 3, 61, 61], start=200, end=335, fill=(116, 244, 255, 235), width=4)
    # Лапки-когти по бокам корпуса
    for lx in (18, 28, 37):
        d.line([(lx, 44), (lx - 4, 53)], fill=(24, 52, 92, 255), width=3)
        d.line([(lx + 2, 18), (lx - 2, 11)], fill=(24, 52, 92, 255), width=2)
    # Маленький полукруглый носик строго посередине переднего края (y=32)
    d.ellipse([45, 28, 54, 36], fill=(242, 192, 66, 255), outline=(92, 58, 16, 255), width=2)
    # Надкрылья (панцирь бронежука)
    d.ellipse([9, 15, 50, 49], fill=(44, 128, 198, 255), outline=(18, 44, 86, 255), width=2)
    d.arc([14, 19, 45, 44], start=195, end=345, fill=(134, 224, 252, 210), width=3)
    # Шов надкрыльев и переднеспинка-щиток (плавно закрывает основание носика)
    d.line([(12, 32), (35, 32)], fill=(22, 64, 118, 255), width=2)
    d.chord([30, 17, 50, 47], start=270, end=90, fill=(32, 96, 164, 255), outline=(18, 44, 86, 255), width=2)
    # Раскрытые крылья в полёте
    if frame_kind == "flap":
        d.polygon([(26, 20), (10, 6), (28, 10)], fill=(154, 232, 255, 190), outline=(44, 110, 158, 230))
    # Глаз на переднем щитке
    if frame_kind == "blink":
        d.line([(38, 26), (45, 26)], fill=(18, 28, 48, 255), width=3)
    else:
        d.ellipse([37, 21, 46, 30], fill=(255, 252, 235, 255), outline=(22, 34, 62, 255))
        d.ellipse([40, 24, 44, 28], fill=(18, 24, 38, 255))
    return img


def build_birds() -> None:
    frames = [
        ("swift_idle", draw_wasp_striker("idle")),
        ("swift_blink", draw_wasp_striker("blink")),
        ("swift_fly", draw_wasp_striker("flap")),
        ("swift_ability", draw_wasp_striker("charge")),
        ("hammer_idle", draw_beetle_striker("idle")),
        ("hammer_blink", draw_beetle_striker("blink")),
        ("hammer_fly", draw_beetle_striker("flap")),
        ("hammer_ability", draw_beetle_striker("charge")),
    ]
    sheet = Image.new("RGBA", (64 * len(frames), 64), (0, 0, 0, 0))
    entries = []
    for idx, (name, tile) in enumerate(frames):
        sheet.paste(tile, (idx * 64, 0))
        entries.append((name, (idx * 64, 0, 64, 64)))
    sheet.save(OUT / "birds.png")
    write_atlas("birds.atlas", entries)


def draw_target_bot(kind: str) -> Image.Image:
    """Кристальные пауко-крабы (фиолетово-янтарные охранники крепости)."""
    img = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    shell = (118, 72, 166, 255) if kind != "hurt" else (206, 98, 92, 255)
    shell_hi = (164, 114, 214, 255) if kind != "hurt" else (238, 144, 134, 255)
    outline = (46, 24, 72, 255)
    # 4 суставчатые лапы по бокам
    for side in (-1, 1):
        cx = 32
        d.line([(cx + side * 14, 34), (cx + side * 24, 26), (cx + side * 28, 42)], fill=outline, width=4)
        d.line([(cx + side * 12, 42), (cx + side * 22, 46), (cx + side * 25, 58)], fill=outline, width=4)
    # Кристальный гребень на спине
    d.polygon([(26, 16), (32, 3), (38, 16)], fill=(252, 196, 62, 255), outline=(120, 72, 18, 255))
    d.polygon([(18, 20), (22, 9), (28, 18)], fill=(244, 162, 48, 255), outline=(120, 72, 18, 255))
    d.polygon([(36, 18), (42, 9), (46, 20)], fill=(244, 162, 48, 255), outline=(120, 72, 18, 255))
    # Панцирь кристального пауко-краба (угловатый шестиугольник)
    body_poly = [(14, 24), (24, 16), (40, 16), (50, 24), (48, 46), (38, 52), (26, 52), (16, 46)]
    d.polygon(body_poly, fill=shell, outline=outline)
    d.polygon([(20, 22), (32, 18), (44, 22), (40, 30), (24, 30)], fill=shell_hi)
    # Тройной янтарный визор паука
    d.rectangle([20, 31, 44, 41], fill=(38, 22, 54, 255), outline=outline)
    if kind == "blink":
        d.line([(23, 36), (41, 36)], fill=(255, 206, 86, 255), width=2)
    elif kind == "hurt":
        d.line([(23, 33), (29, 39)], fill=(255, 110, 90, 255), width=2)
        d.line([(29, 33), (23, 39)], fill=(255, 110, 90, 255))
        d.line([(35, 33), (41, 39)], fill=(255, 110, 90, 255), width=2)
        d.line([(41, 33), (35, 39)], fill=(255, 110, 90, 255), width=2)
    else:
        for ex in (25, 32, 39):
            d.ellipse([ex - 2, 34, ex + 2, 38], fill=(255, 218, 84, 255))
    return img


def build_targets() -> None:
    frames = [
        ("bot_idle", draw_target_bot("idle")),
        ("bot_blink", draw_target_bot("blink")),
        ("bot_hurt", draw_target_bot("hurt")),
    ]
    sheet = Image.new("RGBA", (64 * len(frames), 64), (0, 0, 0, 0))
    entries = []
    for idx, (name, tile) in enumerate(frames):
        sheet.paste(tile, (idx * 64, 0))
        entries.append((name, (idx * 64, 0, 64, 64)))
    sheet.save(OUT / "targets.png")
    write_atlas("targets.atlas", entries)


def build_launcher() -> None:
    """Деревянная катапульта-рогатка: пропорции 64x128 (1:2), совпадающие с игровым размером 56x112."""
    sheet = Image.new("RGBA", (128, 128), (0, 0, 0, 0))
    d = ImageDraw.Draw(sheet)
    # Задняя стойка (0..63)
    d.polygon([(28, 124), (38, 124), (38, 66), (48, 24), (38, 20), (28, 62)],
        fill=(112, 70, 34, 255), outline=(58, 34, 16, 255))
    # Передняя стойка и основание (64..127)
    d.rectangle([86, 66, 102, 126], fill=(144, 92, 46, 255), outline=(64, 36, 18, 255))
    d.polygon([(86, 68), (74, 24), (84, 20), (96, 66)],
        fill=(162, 104, 52, 255), outline=(64, 36, 18, 255))
    d.rectangle([76, 114, 114, 127], fill=(96, 60, 30, 255), outline=(48, 28, 12, 255))
    sheet.save(OUT / "launcher.png")
    write_atlas("launcher.atlas", [("back", (0, 0, 64, 128)), ("front", (64, 0, 64, 128))])


def build_effects() -> None:
    """Атлас частиц (осколки, искры, дым) и звёздного флажка."""
    sheet = Image.new("RGBA", (128, 32), (0, 0, 0, 0))
    d = ImageDraw.Draw(sheet)
    d.ellipse([3, 3, 28, 28], fill=(242, 246, 250, 220))
    d.ellipse([7, 7, 24, 24], fill=(255, 255, 255, 245))
    d.polygon([(36, 14), (58, 6), (60, 22), (40, 26)], fill=(255, 255, 255, 255))
    d.polygon([(80, 2), (85, 11), (94, 16), (85, 21), (80, 30), (75, 21), (66, 16), (75, 11)],
        fill=(255, 248, 196, 255))
    d.ellipse([98, 2, 126, 30], outline=(255, 236, 168, 240), width=4)
    sheet.save(OUT / "effects.png")
    write_atlas("effects.atlas", [
        ("smoke", (0, 0, 32, 32)),
        ("shard", (32, 0, 32, 32)),
        ("spark", (64, 0, 32, 32)),
        ("ring", (96, 0, 32, 32)),
    ])


def build_gui_skin() -> None:
    """Кнопки (пропорции 110x32, близкие к игровым 108x30 / 220x36) и флажки 28x28."""
    sheet = Image.new("RGBA", (192, 128), (0, 0, 0, 0))
    d = ImageDraw.Draw(sheet)
    states = [
        ("normal", (62, 108, 168, 240), (112, 168, 226, 255), (36, 66, 108, 255)),
        ("hover", (82, 138, 204, 245), (154, 208, 255, 255), (46, 86, 138, 255)),
        ("pressed", (44, 80, 128, 245), (76, 124, 178, 255), (24, 46, 82, 255)),
    ]
    entries = []
    for row, (state, base, hi, lo) in enumerate(states):
        y = row * 36
        draw_bevel_rect(d, 0, y, 112, 30, base, hi, lo, (22, 38, 64, 255))
        entries.append((f"btn_{state}", (0, y, 112, 30)))
        draw_bevel_rect(d, 120, y, 26, 26, (32, 50, 74, 240), hi, lo, (22, 38, 64, 255))
        entries.append((f"chk_off_{state}", (120, y, 26, 26)))
        draw_bevel_rect(d, 152, y, 26, 26, (46, 152, 112, 245), (120, 224, 178, 255),
            (28, 96, 68, 255), (22, 38, 64, 255))
        d.line([(158, y + 13), (163, y + 19), (172, y + 7)], fill=(255, 255, 255, 255), width=3)
        entries.append((f"chk_on_{state}", (152, y, 26, 26)))
    sheet.save(OUT / "ui_skin.png")
    write_atlas("ui_skin.atlas", entries)


def build_level_files() -> None:
    """Три уровня осады: по 5 насекомых (2 вида) и уникальные устойчивые конструкции."""
    level1 = """# Plume Siege level 1: Bastion Gate
slingshot 220 518
birds swift swift hammer swift hammer
ground_y 580

# Левая башня (центр x=930)
block stone 870 520 26 120 0
block stone 990 520 26 120 0
block wood 930 449 156 22 0
block ice 885 385 22 106 0
block ice 975 385 22 106 0
block wood 930 322 124 20 0

# Правая башня (центр x=1130)
block wood 1070 520 26 120 0
block wood 1190 520 26 120 0
block stone 1130 449 156 22 0
block stone 1085 385 24 106 0
block stone 1175 385 24 106 0
block wood 1130 322 124 20 0

# Центральный взрывной ящик и мост между башнями
block crate 1030 558 44 44 0
block wood 1030 302 220 20 0

# Верхняя рубка на мосту
block wood 985 248 20 88 0
block wood 1075 248 20 88 0
block stone 1030 194 126 20 0
block crate 1030 164 40 40 0

target 930 558 22
target 1130 558 22
target 930 416 22
target 1130 416 22
target 1030 270 22
"""
    level2 = """# Plume Siege level 2: Frost Pyramid
slingshot 210 518
birds swift hammer swift hammer hammer
ground_y 580

# Передний ледяной щит (x=835)
block ice 835 530 26 100 0
block ice 835 468 48 24 0

# Широкая трёхпролётная платформа (y=525, низ=580, верх=470; балки 890..1030 и 1110..1250 без пересечения)
block wood 905 525 26 110 0
block stone 1015 525 28 110 0
block stone 1125 525 28 110 0
block wood 1235 525 26 110 0
block wood 960 459 144 22 0
block stone 1180 459 144 22 0
block crate 1070 558 44 44 0

# Второй ярус (опоры на 348..448 -> h=100, y=398; перекрытия y=338 -> 328..348)
block wood 920 398 24 100 0
block wood 1000 398 24 100 0
block wood 960 338 116 20 0

block wood 1140 398 24 100 0
block wood 1220 398 24 100 0
block stone 1180 338 116 20 0

# Верхний перекидной свод (опирается на оба перекрытия: 955..1185, низ=328 -> y=318, h=20)
block wood 1070 318 230 20 0
block ice 1015 268 20 80 0
block ice 1125 268 20 80 0
block wood 1070 218 140 20 0

target 960 558 22
target 1180 558 22
target 960 426 22
target 1180 426 22
target 1070 286 22
"""
    level3 = """# Plume Siege level 3: Twin Citadel
slingshot 200 518
birds swift hammer swift hammer hammer
ground_y 580

# Все блоки лежат ровно встык без пересечений (зазор между соседними горизонтальными балками).
# Передний ледовый форпост (x=820..910)
block ice 820 530 26 100 0
block ice 910 530 26 100 0
block wood 865 469 124 22 0

# Центральный взрывной склад (x=965)
block crate 965 558 44 44 0

# Главная дальняя цитадель (x=1020..1260): три опоры + две непересекающиеся балки
block wood 1020 520 26 120 0
block wood 1135 520 26 120 0
block stone 1250 520 26 120 0
block wood 1075 449 114 22 0
block wood 1195 449 114 22 0

# Второй ярус дальней цитадели (y=385, низ=438, верх=332)
block ice 1038 385 22 106 0
block ice 1112 385 22 106 0
block wood 1075 322 106 20 0

block wood 1158 385 22 106 0
block stone 1232 385 22 106 0
block wood 1195 322 106 20 0

# Верхний мостик и взрывной ящик (низ мостика=312 -> y=302, h=20)
block wood 1135 302 150 20 0
block crate 1135 271 42 42 0

# Цели стоят устойчиво на ровных горизонтальных поверхностях, зажатые опорами (без скатывания)
target 865 558 22
target 1075 558 22
target 1195 558 22
target 1075 416 22
target 1195 416 22
"""
    write_text(OUT / "level.txt", level1)
    write_text(OUT / "level1.txt", level1)
    write_text(OUT / "level2.txt", level2)
    write_text(OUT / "level3.txt", level3)


build_sky()
build_hills()
build_clouds()
build_ground()
build_blocks()
build_birds()
build_targets()
build_launcher()
build_effects()
build_gui_skin()
build_level_files()
print("Generated plume_siege assets:", sorted(p.name for p in OUT.iterdir()))
