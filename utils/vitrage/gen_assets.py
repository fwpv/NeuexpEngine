"""Генерация графических ассетов демо VITRAGE.

Запуск из любой папки:
    python utils/vitrage/gen_assets.py [папка_вывода]

Скрипт создаёт фоны, атласы блоков/улучшений/интерфейса и текстовые описания
атласов. Все изображения строятся геометрией, без внешних исходников;
растровые шрифты и звуки лежат отдельно (assets/font, utils/vitrage/gen_sounds.py).
"""

from __future__ import annotations

import math
import random
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops, ImageDraw

PROJECT = Path(__file__).resolve().parents[2]
OUT = Path(sys.argv[1]) if len(sys.argv) > 1 else PROJECT / "assets" / "vitrage"
OUT.mkdir(parents=True, exist_ok=True)

BLOCK_WIDTH = 56
BLOCK_HEIGHT = 26
INK = (44, 36, 56)
BLOCK_STYLES = {
    "crystal": {
        "base": (26, 112, 112), "mid": (61, 178, 165), "light": (182, 240, 222),
        "accent": (255, 250, 230), "glow": (46, 154, 143),
    },
    "hard": {
        "base": (92, 44, 104), "mid": (158, 82, 156), "light": (232, 170, 224),
        "accent": (255, 240, 252), "glow": (154, 77, 150),
    },
    "core": {
        "base": (138, 74, 24), "mid": (222, 150, 44), "light": (255, 214, 128),
        "accent": (255, 248, 220), "glow": (224, 154, 48),
    },
    "explosive": {
        "base": (133, 38, 28), "mid": (216, 80, 48), "light": (255, 158, 110),
        "accent": (255, 240, 190), "glow": (224, 88, 50),
    },
    "gift": {
        "base": (30, 95, 66), "mid": (70, 160, 104), "light": (175, 232, 168),
        "accent": (246, 255, 232), "glow": (86, 176, 110),
    },
    "anchor": {
        "base": (50, 56, 72), "mid": (98, 108, 126), "light": (184, 190, 200),
        "accent": (246, 242, 228), "glow": (108, 118, 136),
    },
}
UPGRADE_STYLES = {
    "wide": {"dark": (29, 78, 102), "mid": (54, 137, 160), "light": (240, 252, 244)},
    "laser": {"dark": (106, 32, 88), "mid": (176, 62, 132), "light": (255, 236, 248)},
    "multiball": {"dark": (126, 82, 20), "mid": (214, 154, 44), "light": (255, 246, 214)},
    "slow": {"dark": (43, 62, 116), "mid": (82, 112, 184), "light": (234, 242, 255)},
    "shield": {"dark": (22, 92, 68), "mid": (52, 152, 112), "light": (234, 255, 240)},
    "life": {"dark": (118, 34, 58), "mid": (196, 76, 100), "light": (255, 236, 240)},
}


def write_text(path: Path, text: str) -> None:
    with open(path, "w", encoding="utf-8", newline="\n") as handle:
        handle.write(text)


def mix(first, second, amount: float):
    return tuple(int(round(first[index] + (second[index] - first[index]) * amount)) for index in range(3))


def darker(color, amount: float):
    return mix(color, (0, 0, 0), amount)


def lighter(color, amount: float):
    return mix(color, (255, 255, 255), amount)


def rgba(color, alpha: int):
    return (color[0], color[1], color[2], max(0, min(255, int(alpha))))


def vertical_gradient(size, top, bottom) -> Image.Image:
    width, height = size
    t = np.linspace(0.0, 1.0, height, dtype=np.float32)[:, None, None]
    top_array = np.array(top[:3], dtype=np.float32)[None, None, :]
    bottom_array = np.array(bottom[:3], dtype=np.float32)[None, None, :]
    rows = top_array * (1.0 - t) + bottom_array * t
    array = np.broadcast_to(rows, (height, width, 3))
    rgba_array = np.empty((height, width, 4), dtype=np.uint8)
    rgba_array[..., :3] = np.clip(array, 0, 255).astype(np.uint8)
    rgba_array[..., 3] = 255
    return Image.fromarray(rgba_array, "RGBA")


def radial_glow(size, color, radius: float, max_alpha: int) -> Image.Image:
    y, x = np.ogrid[0:size, 0:size]
    center = (size - 1) / 2.0
    distance = np.sqrt((x - center) ** 2 + (y - center) ** 2) / max(1.0, radius)
    alpha = np.clip(1.0 - distance, 0.0, 1.0) ** 2 * max_alpha
    array = np.zeros((size, size, 4), dtype=np.uint8)
    array[..., 0] = color[0]
    array[..., 1] = color[1]
    array[..., 2] = color[2]
    array[..., 3] = alpha.astype(np.uint8)
    return Image.fromarray(array, "RGBA")


def pack_atlas(name: str, sprites: dict[str, Image.Image], pad: int = 2, max_width: int = 1024) -> None:
    """Раскладывает спрайты полками и записывает PNG и .atlas рядом."""
    placed = []
    x = y = row_height = 0
    width = 0
    for sprite_name, image in sprites.items():
        if x > 0 and x + image.width > max_width:
            x = 0
            y += row_height + pad
            row_height = 0
        placed.append((sprite_name, x, y, image.width, image.height))
        x += image.width + pad
        row_height = max(row_height, image.height)
        width = max(width, x)
    height = y + row_height + pad
    sheet = Image.new("RGBA", (max(1, width), max(1, height)), (0, 0, 0, 0))
    for sprite_name, sx, sy, sw, sh in placed:
        sheet.paste(sprites[sprite_name], (sx, sy))
    sheet.save(OUT / f"{name}.png")
    lines = [f"{sprite_name} {sx} {sy} {sw} {sh}" for sprite_name, sx, sy, sw, sh in placed]
    write_text(OUT / f"{name}.atlas", "\n".join(lines) + "\n")


def scaled_line(draw, points, color, width: float, scale: int) -> None:
    draw.line([(x * scale, y * scale) for x, y in points], fill=color,
              width=max(1, int(round(width * scale))), joint="curve")


def scaled_polygon(draw, points, fill, outline=None, scale: int = 1) -> None:
    converted = [(x * scale, y * scale) for x, y in points]
    draw.polygon(converted, fill=fill)
    if outline is not None:
        draw.line(converted + [converted[0]], fill=outline, width=scale, joint="curve")


def draw_block_icon(draw, kind: str, style, scale: int, width: int, height: int) -> None:
    cx, cy = BLOCK_WIDTH / 2.0, BLOCK_HEIGHT / 2.0
    light = rgba(style["light"], 255)
    accent = rgba(style["accent"], 255)
    ink = rgba(INK, 255)
    deep = rgba(darker(style["base"], 0.35), 235)
    if kind == "crystal":
        scaled_polygon(draw, [(cx, cy - 9.5), (cx + 7.5, cy), (cx, cy + 9.5), (cx - 7.5, cy)],
                       light, ink, scale)
        scaled_polygon(draw, [(cx, cy - 9.5), (cx + 7.5, cy), (cx, cy + 1.5)],
                       rgba(style["accent"], 150), None, scale)
        scaled_polygon(draw, [(cx, cy + 1.5), (cx + 7.5, cy), (cx, cy + 9.5)],
                       rgba(style["base"], 95), None, scale)
        scaled_line(draw, [(cx, cy - 8.0), (cx, cy + 8.0)], rgba(style["base"], 200), 1.0, scale)
        scaled_line(draw, [(cx - 6.0, cy), (cx - 1.2, cy)], rgba(style["accent"], 235), 1.1, scale)
    elif kind == "hard":
        for dx, dy, half in [(-10.5, 0.5, 5.0), (10.5, 0.5, 5.0)]:
            scaled_polygon(draw, [(cx + dx, cy + dy - half), (cx + dx + half * 0.82, cy + dy),
                                  (cx + dx, cy + dy + half), (cx + dx - half * 0.82, cy + dy)],
                           rgba(style["mid"], 255), ink, scale)
        scaled_polygon(draw, [(cx, cy - 10.5), (cx + 8.0, cy), (cx, cy + 10.5), (cx - 8.0, cy)],
                       light, ink, scale)
        scaled_polygon(draw, [(cx, cy - 7.0), (cx + 4.7, cy), (cx, cy + 7.0), (cx - 4.7, cy)],
                       rgba(style["base"], 235), None, scale)
        scaled_line(draw, [(cx, cy - 5.5), (cx, cy + 5.5)], accent, 1.0, scale)
    elif kind == "core":
        scaled_polygon(draw, [(cx, cy - 10.5), (cx + 9.5, cy), (cx, cy + 10.5), (cx - 9.5, cy)],
                       rgba(style["mid"], 255), ink, scale)
        scaled_polygon(draw, [(cx, cy - 7.5), (cx + 6.5, cy), (cx, cy + 7.5), (cx - 6.5, cy)],
                       deep, rgba(style["accent"], 235), scale)
        draw.ellipse([(cx - 3.4) * scale, (cy - 3.4) * scale, (cx + 3.4) * scale, (cy + 3.4) * scale],
                     fill=accent, outline=ink, width=max(1, int(0.7 * scale)))
        draw.ellipse([(cx - 1.1) * scale, (cy - 1.1) * scale, (cx + 1.1) * scale, (cy + 1.1) * scale],
                     fill=rgba(style["base"], 255))
    elif kind == "explosive":
        points = []
        for index in range(16):
            angle = -math.pi / 2.0 + index * math.pi / 8.0
            radius = 10.5 if index % 2 == 0 else 4.8
            points.append((cx + math.cos(angle) * radius, cy + math.sin(angle) * radius))
        scaled_polygon(draw, points, light, ink, scale)
        scaled_polygon(draw, [(cx, cy - 5.2), (cx + 4.0, cy), (cx, cy + 5.2), (cx - 4.0, cy)],
                       rgba(style["base"], 250), None, scale)
        draw.ellipse([(cx - 1.7) * scale, (cy - 1.7) * scale, (cx + 1.7) * scale, (cy + 1.7) * scale],
                     fill=accent, outline=ink, width=max(1, int(0.5 * scale)))
        for dx, dy in [(-14, -6), (14, 6), (-4, -11), (5, 11)]:
            draw.ellipse([(cx + dx - 1.0) * scale, (cy + dy - 1.0) * scale,
                          (cx + dx + 1.0) * scale, (cy + dy + 1.0) * scale],
                         fill=rgba(INK, 190))
    elif kind == "gift":
        # Знак вопроса собирается дугой и точкой, чтобы читаться на маленьком блоке.
        draw.arc([(cx - 6.5) * scale, (cy - 9.0) * scale, (cx + 6.5) * scale, (cy + 3.0) * scale],
                 start=185, end=405, fill=ink, width=max(2, int(3.4 * scale)))
        draw.arc([(cx - 6.5) * scale, (cy - 9.0) * scale, (cx + 6.5) * scale, (cy + 3.0) * scale],
                 start=185, end=405, fill=accent, width=max(1, int(1.7 * scale)))
        scaled_line(draw, [(cx + 2.2, cy + 0.2), (cx, cy + 3.4), (cx, cy + 5.2)], ink, 3.2, scale)
        scaled_line(draw, [(cx + 2.2, cy + 0.2), (cx, cy + 3.4), (cx, cy + 5.2)], accent, 1.5, scale)
        draw.ellipse([(cx - 1.8) * scale, (cy + 7.0) * scale, (cx + 1.4) * scale, (cy + 10.2) * scale],
                     fill=accent, outline=ink, width=max(1, int(0.6 * scale)))
        for dx, dy in [(-15, 0), (15, 0), (-10, -9), (10, 9)]:
            scaled_polygon(draw, [(cx + dx, cy + dy - 2.2), (cx + dx + 2.2, cy + dy),
                                  (cx + dx, cy + dy + 2.2), (cx + dx - 2.2, cy + dy)],
                           rgba(INK, 160), None, scale)
    elif kind == "anchor":
        # Замок: неразрушаемая опора.
        draw.arc([(cx - 5.5) * scale, (cy - 9.5) * scale, (cx + 5.5) * scale, (cy + 1.5) * scale],
                 start=180, end=360, fill=ink, width=max(2, int(3.4 * scale)))
        draw.arc([(cx - 5.5) * scale, (cy - 9.5) * scale, (cx + 5.5) * scale, (cy + 1.5) * scale],
                 start=180, end=360, fill=accent, width=max(1, int(1.8 * scale)))
        scaled_line(draw, [(cx - 5.0, cy - 4.0), (cx - 5.0, cy + 0.5)], ink, 3.2, scale)
        scaled_line(draw, [(cx + 5.0, cy - 4.0), (cx + 5.0, cy + 0.5)], ink, 3.2, scale)
        scaled_line(draw, [(cx - 5.0, cy - 4.0), (cx - 5.0, cy + 0.5)], accent, 1.5, scale)
        scaled_line(draw, [(cx + 5.0, cy - 4.0), (cx + 5.0, cy + 0.5)], accent, 1.5, scale)
        draw.rounded_rectangle([(cx - 9.0) * scale, (cy - 0.5) * scale, (cx + 9.0) * scale, (cy + 9.5) * scale],
                               radius=2.2 * scale, fill=rgba(style["mid"], 250),
                               outline=ink, width=max(1, int(1.4 * scale)))
        draw.ellipse([(cx - 2.2) * scale, (cy + 2.0) * scale, (cx + 2.2) * scale, (cy + 6.4) * scale],
                     fill=ink)
        scaled_line(draw, [(cx, cy + 4.5), (cx, cy + 7.2)], ink, 1.5, scale)


def make_block(kind: str, stage: int) -> Image.Image:
    style = BLOCK_STYLES[kind]
    scale = 3
    width, height = BLOCK_WIDTH * scale, BLOCK_HEIGHT * scale
    mask = Image.new("L", (width, height), 0)
    mask_draw = ImageDraw.Draw(mask)
    margin = 2 * scale
    radius = 4 * scale
    mask_draw.rounded_rectangle([margin, margin, width - margin - 1, height - margin - 1],
                                radius=radius, fill=255)

    gradient = vertical_gradient((width, height), lighter(style["mid"], 0.12), style["base"])
    layer = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    layer.paste(gradient, (0, 0), mask)
    detail = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    draw = ImageDraw.Draw(detail)

    # Внутренние грани и блик делают блок похожим на гранёный самоцвет.
    scaled_polygon(draw, [(9, 5), (27, 5), (9, 17)], rgba(style["light"], 46), None, scale)
    scaled_polygon(draw, [(42, 21), (52, 12), (52, 21)], rgba(INK, 50), None, scale)
    scaled_polygon(draw, [(47, 5), (52, 5), (52, 11)], rgba(style["accent"], 70), None, scale)
    scaled_line(draw, [(6, 4.6), (50, 4.6)], rgba(style["accent"], 190), 0.9, scale)
    scaled_line(draw, [(6, 21.4), (50, 21.4)], rgba(INK, 90), 0.9, scale)
    draw.rounded_rectangle([margin, margin, width - margin - 1, height - margin - 1],
                           radius=radius, outline=rgba(INK, 255), width=max(1, int(1.4 * scale)))
    draw.rounded_rectangle([margin + 1.5 * scale, margin + 1.5 * scale,
                            width - margin - 1.5 * scale - 1, height - margin - 1.5 * scale - 1],
                           radius=max(1, radius - 1.5 * scale),
                           outline=rgba(style["accent"], 85), width=max(1, int(0.6 * scale)))

    draw_block_icon(draw, kind, style, scale, width, height)
    detail.putalpha(ImageChops.multiply(detail.getchannel("A"), mask))
    layer = Image.alpha_composite(layer, detail)

    if stage > 0:
        shade = Image.new("RGBA", (width, height), (0, 0, 0, 0))
        shade_draw = ImageDraw.Draw(shade, "RGBA")
        shade_draw.rounded_rectangle([margin, margin, width - margin - 1, height - margin - 1],
                                     radius=radius, fill=rgba(INK, 24 + stage * 18))
        layer = Image.alpha_composite(layer, shade)

        cracks = Image.new("RGBA", (width, height), (0, 0, 0, 0))
        crack_draw = ImageDraw.Draw(cracks, "RGBA")
        rng = random.Random((sum(ord(char) for char in kind) * 97) + stage * 31)
        for index in range(2 + stage * 2):
            side = rng.randrange(4)
            if side == 0:
                start = (rng.uniform(12, 44), 4.0)
            elif side == 1:
                start = (rng.uniform(12, 44), 22.0)
            elif side == 2:
                start = (5.0, rng.uniform(7, 19))
            else:
                start = (51.0, rng.uniform(7, 19))
            target = (rng.uniform(17, 39), rng.uniform(8, 19))
            points = []
            for step in range(5):
                t = step / 4.0
                px = start[0] + (target[0] - start[0]) * t
                py = start[1] + (target[1] - start[1]) * t
                if 0 < step < 4:
                    px += rng.uniform(-3.2, 3.2)
                    py += rng.uniform(-2.4, 2.4)
                points.append((max(5.0, min(51.0, px)) * scale, max(3.5, min(22.5, py)) * scale))
            crack_draw.line(points, fill=rgba(INK, 235), width=max(1, int(round(1.15 * scale))),
                            joint="curve")
            highlight = [(x + 0.7 * scale, y + 0.7 * scale) for x, y in points]
            crack_draw.line(highlight, fill=rgba(style["accent"], 105),
                            width=max(1, int(round(0.5 * scale))), joint="curve")
        cracks.putalpha(ImageChops.multiply(cracks.getchannel("A"), mask))
        layer = Image.alpha_composite(layer, cracks)

    return layer.resize((BLOCK_WIDTH, BLOCK_HEIGHT), Image.Resampling.LANCZOS)


def draw_upgrade_icon(draw, kind: str, style, scale: int) -> None:
    cx = cy = 28.0
    light = rgba(style["light"], 255)
    accent = (255, 255, 255, 245)
    dark = rgba(style["dark"], 235)
    if kind == "wide":
        scaled_line(draw, [(18, cy), (38, cy)], accent, 2.4, scale)
        scaled_line(draw, [(18, cy), (23, cy - 5), (23, cy + 5), (18, cy)], accent, 2.0, scale)
        scaled_line(draw, [(38, cy), (33, cy - 5), (33, cy + 5), (38, cy)], accent, 2.0, scale)
    elif kind == "laser":
        scaled_polygon(draw, [(cx, 14), (cx + 5, 25), (cx, 21), (cx - 5, 25)],
                       accent, light, scale)
        scaled_line(draw, [(cx, 22), (cx, 36)], light, 1.8, scale)
        scaled_line(draw, [(cx - 8, 30), (cx - 5, 34)], light, 1.4, scale)
        scaled_line(draw, [(cx + 8, 30), (cx + 5, 34)], light, 1.4, scale)
    elif kind == "multiball":
        for dx, dy, radius in [(-9, -7, 5.3), (8, -4, 5.0), (-1, 8, 5.6)]:
            draw.ellipse([(cx + dx - radius) * scale, (cy + dy - radius) * scale,
                          (cx + dx + radius) * scale, (cy + dy + radius) * scale],
                         fill=rgba(style["light"], 225), outline=accent, width=max(1, int(1.1 * scale)))
            draw.ellipse([(cx + dx - radius * 0.4) * scale, (cy + dy - radius * 0.6) * scale,
                          (cx + dx + radius * 0.1) * scale, (cy + dy - radius * 0.1) * scale],
                         fill=(255, 255, 255, 210))
    elif kind == "slow":
        scaled_polygon(draw, [(cx - 8, cy - 10), (cx + 8, cy - 10), (cx + 1.8, cy), (cx - 1.8, cy)],
                       rgba(style["light"], 110), accent, scale)
        scaled_polygon(draw, [(cx - 1.8, cy), (cx + 1.8, cy), (cx + 8, cy + 10), (cx - 8, cy + 10)],
                       rgba(style["light"], 150), accent, scale)
        scaled_line(draw, [(cx - 10, cy - 11), (cx + 10, cy - 11)], accent, 1.8, scale)
        scaled_line(draw, [(cx - 10, cy + 11), (cx + 10, cy + 11)], accent, 1.8, scale)
        scaled_line(draw, [(cx, cy - 4), (cx, cy + 4)], accent, 1.0, scale)
    elif kind == "shield":
        points = [(cx, cy - 12), (cx + 10, cy - 8), (cx + 9, cy + 3), (cx, cy + 13), (cx - 9, cy + 3),
                  (cx - 10, cy - 8)]
        scaled_polygon(draw, points, rgba(style["light"], 130), accent, scale)
        scaled_line(draw, [(cx, cy - 8), (cx, cy + 8)], accent, 1.6, scale)
        scaled_line(draw, [(cx - 5.5, cy - 2), (cx, cy + 2.5), (cx + 5.5, cy - 2)], accent, 1.6, scale)
    elif kind == "life":
        draw.ellipse([(cx - 11) * scale, (cy - 9) * scale, (cx - 0.5) * scale, (cy + 2.5) * scale], fill=light)
        draw.ellipse([(cx + 0.5) * scale, (cy - 9) * scale, (cx + 11) * scale, (cy + 2.5) * scale], fill=light)
        scaled_polygon(draw, [(cx - 10.5, cy - 1.5), (cx + 10.5, cy - 1.5), (cx, cy + 13)],
                       light, accent, scale)
        draw.ellipse([(cx - 7) * scale, (cy - 6) * scale, (cx - 3) * scale, (cy - 2) * scale],
                     fill=(255, 255, 255, 185))
    else:
        scaled_line(draw, [(cx - 8, cy), (cx + 8, cy)], accent, 2.2, scale)
    _ = dark


def make_upgrade(kind: str, phase: int) -> Image.Image:
    style = UPGRADE_STYLES[kind]
    final = 40
    scale = 3
    size = final * scale
    sprite = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    sprite = Image.alpha_composite(sprite, radial_glow(size, style["light"], size * 0.48, 34))
    body = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(body)
    center = size / 2.0
    outer = 15.0 * scale
    inner = 11.6 * scale
    outer_points = [(center + math.cos(-math.pi / 2 + index * math.pi / 3) * outer,
                     center + math.sin(-math.pi / 2 + index * math.pi / 3) * outer) for index in range(6)]
    inner_points = [(center + math.cos(-math.pi / 2 + index * math.pi / 3) * inner,
                     center + math.sin(-math.pi / 2 + index * math.pi / 3) * inner) for index in range(6)]
    # Плоская тень и толстая тёмная обводка дают жетону печатный, ретро-вид.
    shadow_points = [(x + 1.5 * scale, y + 1.5 * scale) for x, y in outer_points]
    draw.polygon(shadow_points, fill=rgba(INK, 70))
    draw.polygon(outer_points, fill=rgba(style["dark"], 255))
    draw.line(outer_points + [outer_points[0]], fill=rgba(INK, 255), width=max(2, int(1.9 * scale)),
              joint="curve")
    draw.polygon(inner_points, fill=rgba(style["mid"], 255))
    draw.line(inner_points + [inner_points[0]], fill=rgba(lighter(style["mid"], 0.35), 255),
              width=max(1, int(0.9 * scale)),
              joint="curve")
    accents = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    accent_draw = ImageDraw.Draw(accents)
    # Верхняя грань и блик.
    accent_draw.polygon([(center - outer * 0.62, center - outer * 0.42),
                         (center, center - outer * 0.95),
                         (center + outer * 0.55, center - outer * 0.5),
                         (center + outer * 0.05, center - outer * 0.25)],
                        fill=rgba(lighter(style["light"], 0.25), 60))
    accent_draw.ellipse([center - 17 * scale, center - 17 * scale, center + 17 * scale, center + 17 * scale],
                        outline=rgba(style["dark"], 40), width=max(1, scale))
    # Три искры на орбите: четыре фазы образуют бесшовную анимацию вращения.
    for index in range(3):
        angle = -math.pi / 2.0 + phase * math.pi / 2.0 + index * 2.0 * math.pi / 3.0
        orbit = 18.2 * scale
        dot_x = center + math.cos(angle) * orbit
        dot_y = center + math.sin(angle) * orbit
        radius = 1.35 * scale
        accent_draw.ellipse([dot_x - radius, dot_y - radius, dot_x + radius, dot_y + radius],
                            fill=rgba(lighter(style["light"], 0.35), 255),
                            outline=rgba(INK, 220), width=max(1, int(0.5 * scale)))
    body = Image.alpha_composite(body, accents)
    sprite = Image.alpha_composite(sprite, body)
    # Иконка рисуется в системе координат 56×56 вокруг центра 28×28.
    icon_scale = scale
    # Переносим начало координат иконки на центр спрайта через временный слой.
    icon = Image.new("RGBA", (56, 56), (0, 0, 0, 0))
    icon_draw = ImageDraw.Draw(icon)
    draw_upgrade_icon(icon_draw, kind, style, 1)
    icon = icon.resize((56 * icon_scale, 56 * icon_scale), Image.Resampling.LANCZOS)
    sprite.alpha_composite(icon, (int(center - 28 * icon_scale), int(center - 28 * icon_scale)))
    return sprite.resize((final, final), Image.Resampling.LANCZOS)


def make_button(width: int, height: int, state: str) -> Image.Image:
    scale = 2
    work_width, work_height = width * scale, height * scale
    shadow = 3
    if state == "normal":
        top, bottom, border, accent, shadow_alpha = (255, 250, 236), (242, 228, 200), INK, (216, 76, 46), 95
        shift = 0.0
    elif state == "hover":
        top, bottom, border, accent, shadow_alpha = (255, 232, 160), (247, 201, 100), INK, (196, 58, 30), 100
        shift = 0.0
    elif state == "pressed":
        top, bottom, border, accent, shadow_alpha = (230, 208, 168), (217, 190, 144), INK, (158, 46, 24), 65
        shift = 1.5
    else:  # disabled
        top, bottom, border, accent, shadow_alpha = (239, 231, 215), (226, 214, 192), (150, 136, 116), (178, 160, 134), 45
        shift = 0.0

    radius = int(height * 0.22 * scale)
    face_width = (width - shadow) * scale
    face_height = (height - shadow) * scale
    face_x = int(shift * scale)
    face_y = int(shift * scale)
    face_box = [face_x, face_y, face_x + face_width - 1, face_y + face_height - 1]

    layer = Image.new("RGBA", (work_width, work_height), (0, 0, 0, 0))
    ImageDraw.Draw(layer).rounded_rectangle(
        [face_box[0] + shadow * scale, face_box[1] + shadow * scale,
         face_box[2] + shadow * scale, face_box[3] + shadow * scale],
        radius=radius, fill=rgba(INK, shadow_alpha))

    mask = Image.new("L", (work_width, work_height), 0)
    ImageDraw.Draw(mask).rounded_rectangle(face_box, radius=radius, fill=255)
    gradient = vertical_gradient((work_width, work_height), top, bottom)
    face = Image.new("RGBA", (work_width, work_height), (0, 0, 0, 0))
    face.paste(gradient, (0, 0), mask)
    detail = Image.new("RGBA", (work_width, work_height), (0, 0, 0, 0))
    draw = ImageDraw.Draw(detail)

    # Верхний внутренний блик и цветная полоса-акцент слева.
    draw.rounded_rectangle(
        [face_box[0] + 2 * scale, face_box[1] + 2 * scale, face_box[2] - 2 * scale, face_box[3] - 2 * scale],
        radius=max(1, radius - 2 * scale), outline=rgba(lighter(top, 0.35), 105), width=max(1, scale // 2))
    bar_left = face_x + 7 * scale
    bar_right = face_x + 11 * scale
    bar_top = face_y + int(face_height * 0.24)
    bar_bottom = face_y + face_height - int(face_height * 0.24)
    draw.rounded_rectangle([bar_left, bar_top, bar_right, bar_bottom],
                           radius=max(1, 2 * scale), fill=rgba(accent, 255))
    draw.rectangle([bar_left, bar_top, bar_left + max(1, scale // 2), bar_bottom],
                   fill=rgba(lighter(accent, 0.45), 255))
    if state in ("normal", "hover", "pressed"):
        # Короткие наклонные насечки справа.
        alpha = 120 if state == "normal" else 175 if state == "hover" else 90
        for offset in (0, 7 * scale):
            draw.line([
                (face_box[2] - 24 * scale + offset, face_y + int(face_height * 0.26)),
                (face_box[2] - 17 * scale + offset, face_y + face_height - int(face_height * 0.26)),
            ], fill=rgba(INK, alpha // 2), width=max(1, scale // 2))

    detail.putalpha(ImageChops.multiply(detail.getchannel("A"), mask))
    face = Image.alpha_composite(face, detail)
    layer = Image.alpha_composite(layer, face)
    ImageDraw.Draw(layer).rounded_rectangle(
        face_box, radius=radius, outline=rgba(border, 255 if state != "disabled" else 170),
        width=max(1, int(1.5 * scale)))
    return layer.resize((width, height), Image.Resampling.LANCZOS)


def make_checkbox(checked: bool, state: str) -> Image.Image:
    scale = 4
    final = 24
    size = final * scale
    if state == "normal":
        top, bottom, border = (255, 250, 236), (242, 228, 200), INK
    elif state == "hover":
        top, bottom, border = (255, 232, 160), (247, 201, 100), INK
    elif state == "pressed":
        top, bottom, border = (232, 211, 173), (221, 196, 152), INK
    else:
        top, bottom, border = (239, 231, 215), (226, 214, 192), (150, 136, 116)
    accent = (216, 76, 46)
    if checked:
        if state == "disabled":
            top, bottom = (196, 166, 154), (172, 142, 134)
        elif state == "hover":
            top, bottom = lighter(accent, 0.30), lighter(accent, 0.08)
        elif state == "pressed":
            top, bottom = accent, darker(accent, 0.15)
        else:
            top, bottom = lighter(accent, 0.18), accent

    face_box = [1 * scale, 1 * scale, 21 * scale, 21 * scale]
    radius = 5 * scale
    layer = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    ImageDraw.Draw(layer).rounded_rectangle(
        [face_box[0] + 2 * scale, face_box[1] + 2 * scale, face_box[2] + 2 * scale, face_box[3] + 2 * scale],
        radius=radius, fill=rgba(INK, 55 if state != "disabled" else 30))
    mask = Image.new("L", (size, size), 0)
    ImageDraw.Draw(mask).rounded_rectangle(face_box, radius=radius, fill=255)
    gradient = vertical_gradient((size, size), top, bottom)
    face = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    face.paste(gradient, (0, 0), mask)

    accents = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    accent_draw = ImageDraw.Draw(accents)
    if checked:
        check = [(5.6, 12.2), (10.0, 16.6), (18.2, 7.2)]
        scaled_line(accent_draw, check, rgba(INK, 150), 3.4, scale)
        scaled_line(accent_draw, check, rgba((255, 250, 236), 255 if state != "disabled" else 170), 2.2, scale)
    elif state == "hover":
        scaled_line(accent_draw, [(5.6, 12.2), (10.0, 16.6), (18.2, 7.2)], rgba(accent, 100), 1.2, scale)
    accents.putalpha(ImageChops.multiply(accents.getchannel("A"), mask))
    face = Image.alpha_composite(face, accents)
    layer = Image.alpha_composite(layer, face)
    ImageDraw.Draw(layer).rounded_rectangle(
        face_box, radius=radius, outline=rgba(border, 255 if state != "disabled" else 170),
        width=max(1, int(1.3 * scale)))
    return layer.resize((final, final), Image.Resampling.LANCZOS)


def make_backdrop() -> None:
    width, height = 1280, 720
    y, x = np.mgrid[0:height, 0:width].astype(np.float32)
    top = np.array([251, 241, 220], dtype=np.float32)
    bottom = np.array([238, 219, 181], dtype=np.float32)
    t = (y / (height - 1))[..., None]
    array = top * (1.0 - t) + bottom * t
    glows = [
        (250.0, 100.0, 460.0, 300.0, (255, 204, 120), 0.18),
        (1040.0, 620.0, 500.0, 340.0, (242, 150, 118), 0.10),
        (80.0, 680.0, 460.0, 320.0, (118, 172, 160), 0.09),
    ]
    for cx, cy, rx, ry, color, strength in glows:
        distance = ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2
        falloff = np.exp(-distance * 2.2) * strength
        array += falloff[..., None] * np.array(color, dtype=np.float32)
    rng = np.random.default_rng(7)
    array += rng.normal(0.0, 0.8, size=(height, width, 1)).astype(np.float32)
    rgba_array = np.empty((height, width, 4), dtype=np.uint8)
    rgba_array[..., :3] = np.clip(array, 0, 255).astype(np.uint8)
    rgba_array[..., 3] = 255
    image = Image.fromarray(rgba_array, "RGBA")

    overlay = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    draw = ImageDraw.Draw(overlay)
    # Лучи солнца расходятся из-за нижнего левого угла.
    ray_x, ray_y = 80.0, 790.0
    for index in range(0, 36, 2):
        start = math.radians(index * 10.0)
        end = math.radians(index * 10.0 + 10.0)
        draw.polygon([
            (ray_x, ray_y),
            (ray_x + math.cos(start) * 1700, ray_y + math.sin(start) * 1700),
            (ray_x + math.cos(end) * 1700, ray_y + math.sin(end) * 1700),
        ], fill=(255, 247, 224, 62))

    # Крупное солнце выглядывает из-за верхнего края панели меню.
    sun_x, sun_y = 1124.0, 88.0
    for radius, color, band in [
        (196, (36, 139, 136, 46), 24),
        (154, (232, 171, 48, 58), 18),
        (116, (216, 76, 46, 52), 16),
        (76, (44, 36, 56, 44), 12),
    ]:
        draw.ellipse([sun_x - radius, sun_y - radius, sun_x + radius, sun_y + radius],
                     outline=color, width=band)
    draw.ellipse([sun_x - 36, sun_y - 36, sun_x + 36, sun_y + 36], fill=(232, 171, 48, 190))
    for index in range(18):
        angle = math.radians(index * 20.0 + 10.0)
        draw.line([
            (sun_x + math.cos(angle) * 214.0, sun_y + math.sin(angle) * 214.0),
            (sun_x + math.cos(angle) * 242.0, sun_y + math.sin(angle) * 242.0),
        ], fill=(232, 171, 48, 80), width=3)

    # Дуги рассвета под заголовком.
    for radius, color in [
        (300, (216, 76, 46, 34)),
        (348, (232, 171, 48, 40)),
        (396, (36, 139, 136, 34)),
    ]:
        draw.arc([320 - radius, 720 - radius, 320 + radius, 720 + radius],
                 start=180, end=360, fill=color, width=9)

    # Полутоновые точки в углах.
    for row in range(7):
        for column in range(10):
            radius = 4.4 - (column + row) * 0.35
            if radius > 1.0:
                px = 26 + column * 15
                py = 28 + row * 15
                draw.ellipse([px - radius, py - radius, px + radius, py + radius], fill=(44, 36, 56, 46))
    for row in range(4):
        for column in range(8):
            radius = max(1.2, 4.0 - row * 0.6)
            px = 1100 + column * 16
            py = 618 + row * 16
            draw.ellipse([px - radius, py - radius, px + radius, py + radius], fill=(216, 76, 46, 58))

    # Пунктирный разделитель между заголовком и панелью меню.
    for yy in range(112, 632, 16):
        draw.rectangle([742, yy, 746, yy + 8], fill=(44, 36, 56, 85))
    for yy, color in [(112, (216, 76, 46, 210)), (372, (36, 139, 136, 190)), (632, (232, 171, 48, 220))]:
        draw.polygon([(744, yy - 8), (752, yy), (744, yy + 8), (736, yy)], fill=color)

    # Ретро-звёздочки.
    for sx, sy, size, color in [
        (634, 152, 9, (216, 76, 46, 165)),
        (682, 552, 6, (36, 139, 136, 150)),
        (60, 564, 7, (232, 171, 48, 185)),
        (716, 420, 5, (44, 36, 56, 120)),
    ]:
        inner = size * 0.28
        draw.polygon([
            (sx, sy - size), (sx + inner, sy - inner), (sx + size, sy), (sx + inner, sy + inner),
            (sx, sy + size), (sx - inner, sy + inner), (sx - size, sy), (sx - inner, sy - inner),
        ], fill=color)

    # Шахматная ретро-лента вдоль нижнего края.
    cell = 16
    band_top = height - 32
    draw.rectangle([0, band_top, width, height], fill=(250, 242, 222, 255))
    for row in range(2):
        for column in range(width // cell):
            if (row + column) % 2 == 0:
                x0 = column * cell
                y0 = band_top + row * cell
                draw.rectangle([x0, y0, x0 + cell - 1, y0 + cell - 1], fill=(44, 36, 56, 205))
    draw.rectangle([0, band_top, width, band_top + 2], fill=(44, 36, 56, 180))
    image = Image.alpha_composite(image, overlay)

    image.save(OUT / "backdrop.png")


def make_field() -> None:
    width, height = 800, 600
    y, x = np.mgrid[0:height, 0:width].astype(np.float32)
    top = np.array([250, 243, 224], dtype=np.float32)
    bottom = np.array([237, 232, 210], dtype=np.float32)
    t = (y / (height - 1))[..., None]
    array = top * (1.0 - t) + bottom * t
    for cx, cy, rx, ry, color, strength in [
        (400.0, 0.0, 360.0, 220.0, (255, 205, 120), 0.16),
        (70.0, 560.0, 340.0, 240.0, (118, 176, 164), 0.12),
        (730.0, 520.0, 300.0, 220.0, (242, 150, 120), 0.10),
    ]:
        distance = ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2
        array += (np.exp(-distance * 2.4) * strength)[..., None] * np.array(color, dtype=np.float32)
    rng = np.random.default_rng(11)
    array += rng.normal(0.0, 0.6, size=(height, width, 1)).astype(np.float32)
    rgba_array = np.empty((height, width, 4), dtype=np.uint8)
    rgba_array[..., :3] = np.clip(array, 0, 255).astype(np.uint8)
    rgba_array[..., 3] = 255
    image = Image.fromarray(rgba_array, "RGBA")
    overlay = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    draw = ImageDraw.Draw(overlay)

    # Бледные лучи из центра поля и разноцветные кольца.
    center = (400.0, 330.0)
    for index in range(0, 36, 2):
        start = math.radians(index * 10.0)
        end = math.radians(index * 10.0 + 10.0)
        draw.polygon([
            center,
            (center[0] + math.cos(start) * 720, center[1] + math.sin(start) * 720),
            (center[0] + math.cos(end) * 720, center[1] + math.sin(end) * 720),
        ], fill=(255, 250, 236, 14))
    for radius, color, band in [
        (78, (36, 139, 136, 44), 2),
        (132, (216, 76, 46, 34), 2),
        (198, (232, 171, 48, 48), 3),
        (282, (57, 93, 168, 30), 2),
    ]:
        draw.ellipse([center[0] - radius, center[1] - radius, center[0] + radius, center[1] + radius],
                     outline=color, width=band)

    # Сетка «витража»: тонкие линии, не спорящие с блоками.
    for gx in range(20, width - 19, 40):
        draw.line([(gx, 20), (gx, height - 20)], fill=(44, 36, 56, 18), width=1)
    for gy in range(20, height - 19, 40):
        draw.line([(20, gy), (width - 20, gy)], fill=(44, 36, 56, 18), width=1)
    for gx in range(20, width - 19, 120):
        draw.line([(gx, 20), (gx, height - 20)], fill=(44, 36, 56, 32), width=1)
    for gy in range(20, height - 19, 120):
        draw.line([(20, gy), (width - 20, gy)], fill=(44, 36, 56, 32), width=1)
    draw.line([(20, 330), (width - 20, 330)], fill=(44, 36, 56, 26), width=1)
    draw.line([(400, 20), (400, height - 20)], fill=(44, 36, 56, 26), width=1)
    draw.rectangle([20, 20, width - 21, height - 21], outline=(44, 36, 56, 105), width=2)
    draw.rectangle([28, 28, width - 29, height - 29], outline=(44, 36, 56, 38), width=1)
    for corner in ((20, 20), (width - 20, 20), (20, height - 20), (width - 20, height - 20)):
        draw.rectangle([corner[0] - 8, corner[1] - 8, corner[0] + 8, corner[1] + 8],
                       outline=(216, 76, 46, 150), width=2)
        draw.rectangle([corner[0] - 2, corner[1] - 2, corner[0] + 2, corner[1] + 2],
                       fill=(44, 36, 56, 125))
    for row in range(4):
        for column in range(6):
            radius = max(1.0, 3.0 - column * 0.35)
            px = 34 + column * 14
            py = height - 90 + row * 14
            draw.ellipse([px - radius, py - radius, px + radius, py + radius], fill=(44, 36, 56, 30))
    image = Image.alpha_composite(image, overlay)
    image.save(OUT / "field.png")


def build_assets() -> None:
    blocks = {}
    for kind in ("crystal", "hard", "core", "explosive", "gift", "anchor"):
        for stage in range(3):
            blocks[f"{kind}_{stage}"] = make_block(kind, stage)
    pack_atlas("blocks", blocks, pad=2, max_width=1024)

    upgrades = {
        f"upgrade_{kind}_{phase}": make_upgrade(kind, phase)
        for kind in UPGRADE_STYLES
        for phase in range(4)
    }
    pack_atlas("upgrades", upgrades, pad=3, max_width=512)

    interface = {}
    states = ("normal", "hover", "pressed", "disabled")
    for state in states:
        interface[f"btn_wide_{state}"] = make_button(320, 64, state)
        interface[f"btn_small_{state}"] = make_button(96, 56, state)
    for state in states:
        interface[f"check_off_{state}"] = make_checkbox(False, state)
        interface[f"check_on_{state}"] = make_checkbox(True, state)
    pack_atlas("ui", interface, pad=2, max_width=1024)

    make_backdrop()
    make_field()
    print("Generated vitrage image assets in", OUT)


if __name__ == "__main__":
    build_assets()
