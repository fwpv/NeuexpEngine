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
BLOCK_STYLES = {
    "crystal": {
        "base": (8, 58, 82), "mid": (18, 136, 172), "light": (82, 232, 255),
        "accent": (212, 252, 255), "glow": (64, 220, 255),
    },
    "hard": {
        "base": (42, 22, 82), "mid": (103, 56, 176), "light": (192, 134, 255),
        "accent": (240, 218, 255), "glow": (170, 108, 255),
    },
    "core": {
        "base": (94, 40, 9), "mid": (196, 104, 26), "light": (255, 186, 84),
        "accent": (255, 240, 190), "glow": (255, 160, 64),
    },
    "explosive": {
        "base": (94, 14, 22), "mid": (211, 46, 54), "light": (255, 126, 94),
        "accent": (255, 240, 168), "glow": (255, 82, 72),
    },
    "gift": {
        "base": (10, 80, 64), "mid": (24, 170, 128), "light": (112, 255, 204),
        "accent": (232, 255, 244), "glow": (84, 255, 196),
    },
    "anchor": {
        "base": (26, 34, 48), "mid": (68, 82, 104), "light": (142, 160, 184),
        "accent": (214, 230, 248), "glow": (104, 144, 188),
    },
}
UPGRADE_STYLES = {
    "wide": {"dark": (8, 58, 78), "mid": (24, 150, 186), "light": (86, 236, 255)},
    "laser": {"dark": (78, 20, 66), "mid": (190, 60, 160), "light": (255, 118, 224)},
    "multiball": {"dark": (86, 52, 12), "mid": (210, 142, 34), "light": (255, 216, 108)},
    "slow": {"dark": (32, 44, 96), "mid": (78, 104, 200), "light": (160, 188, 255)},
    "shield": {"dark": (10, 66, 50), "mid": (30, 156, 116), "light": (108, 244, 190)},
    "life": {"dark": (86, 22, 42), "mid": (200, 62, 92), "light": (255, 134, 158)},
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
    deep = rgba(darker(style["base"], 0.35), 235)
    if kind == "crystal":
        scaled_polygon(draw, [(cx, cy - 9.5), (cx + 7.5, cy), (cx, cy + 9.5), (cx - 7.5, cy)],
                       rgba(style["mid"], 255), light, scale)
        scaled_polygon(draw, [(cx, cy - 9.5), (cx + 7.5, cy), (cx, cy + 1.5)], rgba(style["light"], 200), None, scale)
        scaled_polygon(draw, [(cx, cy - 9.5), (cx - 7.5, cy), (cx, cy + 1.5)], rgba(style["light"], 95), None, scale)
        scaled_line(draw, [(cx, cy - 8.5), (cx, cy + 8.5)], accent, 1.1, scale)
        scaled_line(draw, [(cx - 6.3, cy), (cx - 1.0, cy)], rgba(style["accent"], 160), 0.8, scale)
    elif kind == "hard":
        for dx, dy, half in [(-10.5, 0.5, 5.0), (10.5, 0.5, 5.0)]:
            scaled_polygon(draw, [(cx + dx, cy + dy - half), (cx + dx + half * 0.82, cy + dy),
                                  (cx + dx, cy + dy + half), (cx + dx - half * 0.82, cy + dy)],
                           rgba(style["mid"], 225), light, scale)
        scaled_polygon(draw, [(cx, cy - 10.5), (cx + 8.0, cy), (cx, cy + 10.5), (cx - 8.0, cy)],
                       rgba(style["light"], 180), accent, scale)
        scaled_polygon(draw, [(cx, cy - 7.0), (cx + 4.7, cy), (cx, cy + 7.0), (cx - 4.7, cy)],
                       rgba(style["base"], 230), None, scale)
        scaled_line(draw, [(cx, cy - 5.5), (cx, cy + 5.5)], accent, 1.0, scale)
    elif kind == "core":
        scaled_polygon(draw, [(cx, cy - 10.5), (cx + 9.5, cy), (cx, cy + 10.5), (cx - 9.5, cy)],
                       rgba(style["mid"], 255), light, scale)
        scaled_polygon(draw, [(cx, cy - 7.5), (cx + 6.5, cy), (cx, cy + 7.5), (cx - 6.5, cy)],
                       deep, rgba(style["light"], 220), scale)
        draw.ellipse([(cx - 3.4) * scale, (cy - 3.4) * scale, (cx + 3.4) * scale, (cy + 3.4) * scale],
                     fill=accent, outline=rgba(style["light"], 255), width=max(1, scale // 2))
        draw.ellipse([(cx - 1.1) * scale, (cy - 1.1) * scale, (cx + 1.1) * scale, (cy + 1.1) * scale],
                     fill=rgba(style["light"], 255))
    elif kind == "explosive":
        points = []
        for index in range(16):
            angle = -math.pi / 2.0 + index * math.pi / 8.0
            radius = 10.5 if index % 2 == 0 else 4.8
            points.append((cx + math.cos(angle) * radius, cy + math.sin(angle) * radius))
        scaled_polygon(draw, points, rgba(style["light"], 255), accent, scale)
        scaled_polygon(draw, [(cx, cy - 5.2), (cx + 4.0, cy), (cx, cy + 5.2), (cx - 4.0, cy)],
                       rgba(style["base"], 245), None, scale)
        draw.ellipse([(cx - 1.7) * scale, (cy - 1.7) * scale, (cx + 1.7) * scale, (cy + 1.7) * scale],
                     fill=accent)
        for dx, dy in [(-14, -6), (14, 6), (-4, -11), (5, 11)]:
            draw.ellipse([(cx + dx - 1.0) * scale, (cy + dy - 1.0) * scale,
                          (cx + dx + 1.0) * scale, (cy + dy + 1.0) * scale], fill=rgba(style["light"], 210))
    elif kind == "gift":
        # Знак вопроса собирается дугой и точкой, чтобы читаться на маленьком блоке.
        draw.arc([(cx - 6.5) * scale, (cy - 9.0) * scale, (cx + 6.5) * scale, (cy + 3.0) * scale],
                 start=185, end=405, fill=rgba(style["light"], 255), width=max(2, int(2.2 * scale)))
        scaled_line(draw, [(cx + 2.2, cy + 0.2), (cx, cy + 3.4), (cx, cy + 5.2)], accent, 2.0, scale)
        draw.ellipse([(cx - 1.8) * scale, (cy + 7.0) * scale, (cx + 1.4) * scale, (cy + 10.2) * scale],
                     fill=rgba(style["accent"], 255), outline=rgba(style["light"], 255), width=max(1, scale // 2))
        for dx, dy in [(-15, 0), (15, 0), (-10, -9), (10, 9)]:
            scaled_polygon(draw, [(cx + dx, cy + dy - 2.2), (cx + dx + 2.2, cy + dy),
                                  (cx + dx, cy + dy + 2.2), (cx + dx - 2.2, cy + dy)],
                           rgba(style["accent"], 170), None, scale)
    elif kind == "anchor":
        # Замок: неразрушаемая опора.
        draw.arc([(cx - 5.5) * scale, (cy - 9.5) * scale, (cx + 5.5) * scale, (cy + 1.5) * scale],
                 start=180, end=360, fill=rgba(style["light"], 255), width=max(2, int(2.0 * scale)))
        scaled_line(draw, [(cx - 5.0, cy - 4.0), (cx - 5.0, cy + 0.5)], rgba(style["light"], 255), 2.0, scale)
        scaled_line(draw, [(cx + 5.0, cy - 4.0), (cx + 5.0, cy + 0.5)], rgba(style["light"], 255), 2.0, scale)
        draw.rounded_rectangle([(cx - 9.0) * scale, (cy - 0.5) * scale, (cx + 9.0) * scale, (cy + 9.5) * scale],
                               radius=2.2 * scale, fill=rgba(style["mid"], 250),
                               outline=rgba(style["accent"], 255), width=max(1, int(1.2 * scale)))
        draw.ellipse([(cx - 2.2) * scale, (cy + 2.0) * scale, (cx + 2.2) * scale, (cy + 6.4) * scale],
                     fill=rgba(style["base"], 255))
        scaled_line(draw, [(cx, cy + 4.5), (cx, cy + 7.2)], rgba(style["base"], 255), 1.5, scale)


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

    gradient = vertical_gradient((width, height), lighter(style["mid"], 0.05), style["base"])
    layer = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    layer.paste(gradient, (0, 0), mask)
    detail = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    draw = ImageDraw.Draw(detail)

    # Внутренние грани и блик делают блок похожим на гранёный самоцвет.
    scaled_polygon(draw, [(9, 5), (27, 5), (9, 17)], rgba(style["light"], 34), None, scale)
    scaled_polygon(draw, [(42, 21), (52, 12), (52, 21)], rgba((0, 0, 0), 50), None, scale)
    scaled_polygon(draw, [(47, 5), (52, 5), (52, 11)], rgba(style["accent"], 42), None, scale)
    scaled_line(draw, [(6, 4.6), (50, 4.6)], rgba(style["accent"], 150), 0.8, scale)
    scaled_line(draw, [(6, 21.4), (50, 21.4)], rgba((0, 0, 0), 80), 0.8, scale)
    draw.rounded_rectangle([margin, margin, width - margin - 1, height - margin - 1],
                           radius=radius, outline=rgba(style["glow"], 235), width=max(1, int(1.2 * scale)))

    draw_block_icon(draw, kind, style, scale, width, height)
    detail.putalpha(ImageChops.multiply(detail.getchannel("A"), mask))
    layer = Image.alpha_composite(layer, detail)

    if stage > 0:
        shade = Image.new("RGBA", (width, height), (0, 0, 0, 0))
        shade_draw = ImageDraw.Draw(shade, "RGBA")
        shade_draw.rounded_rectangle([margin, margin, width - margin - 1, height - margin - 1],
                                     radius=radius, fill=(2, 5, 14, 26 + stage * 18))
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
            crack_draw.line(points, fill=(3, 7, 16, 235), width=max(1, int(round(1.15 * scale))),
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
    sprite = Image.alpha_composite(sprite, radial_glow(size, style["light"], size * 0.48, 88))
    body = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(body)
    center = size / 2.0
    outer = 15.0 * scale
    inner = 11.6 * scale
    outer_points = [(center + math.cos(-math.pi / 2 + index * math.pi / 3) * outer,
                     center + math.sin(-math.pi / 2 + index * math.pi / 3) * outer) for index in range(6)]
    inner_points = [(center + math.cos(-math.pi / 2 + index * math.pi / 3) * inner,
                     center + math.sin(-math.pi / 2 + index * math.pi / 3) * inner) for index in range(6)]
    draw.polygon(outer_points, fill=rgba(darker(style["dark"], 0.15), 255))
    draw.line(outer_points + [outer_points[0]], fill=rgba(style["light"], 255), width=max(1, int(1.6 * scale)),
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
                        fill=rgba(lighter(style["light"], 0.25), 70))
    accent_draw.ellipse([center - 17 * scale, center - 17 * scale, center + 17 * scale, center + 17 * scale],
                        outline=rgba(style["light"], 30), width=max(1, scale))
    # Три искры на орбите: четыре фазы образуют бесшовную анимацию вращения.
    for index in range(3):
        angle = -math.pi / 2.0 + phase * math.pi / 2.0 + index * 2.0 * math.pi / 3.0
        orbit = 18.2 * scale
        dot_x = center + math.cos(angle) * orbit
        dot_y = center + math.sin(angle) * orbit
        radius = 1.35 * scale
        accent_draw.ellipse([dot_x - radius, dot_y - radius, dot_x + radius, dot_y + radius],
                            fill=rgba(lighter(style["light"], 0.35), 240))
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


def chamfered_points(width: float, height: float, cut: float):
    return [(cut, 0), (width - cut, 0), (width, cut), (width, height - cut),
            (width - cut, height), (cut, height), (0, height - cut), (0, cut)]


def make_button(width: int, height: int, state: str) -> Image.Image:
    scale = 2
    work_width, work_height = width * scale, height * scale
    cut = max(6.0, height * 0.16)
    if state == "normal":
        top, bottom, border, accent = (20, 34, 62), (10, 18, 36), (74, 204, 230), (76, 230, 255)
    elif state == "hover":
        top, bottom, border, accent = (30, 58, 92), (14, 28, 52), (150, 244, 255), (174, 250, 255)
    elif state == "pressed":
        top, bottom, border, accent = (9, 20, 38), (7, 13, 26), (48, 148, 178), (48, 186, 214)
    else:  # disabled
        top, bottom, border, accent = (24, 28, 40), (15, 18, 28), (62, 78, 104), (84, 98, 124)

    mask = Image.new("L", (work_width, work_height), 0)
    ImageDraw.Draw(mask).polygon([(x * scale, y * scale) for x, y in chamfered_points(width, height, cut)], fill=255)
    gradient = vertical_gradient((work_width, work_height), top, bottom)
    layer = Image.new("RGBA", (work_width, work_height), (0, 0, 0, 0))
    layer.paste(gradient, (0, 0), mask)
    detail = Image.new("RGBA", (work_width, work_height), (0, 0, 0, 0))
    draw = ImageDraw.Draw(detail)

    sheen = [(0, cut), (width * 0.48, cut), (width * 0.30, height - cut), (0, height - cut)]
    scaled_polygon(draw, sheen, rgba(lighter(accent, 0.1), 16 if state != "disabled" else 7), None, scale)
    if state in ("normal", "hover", "pressed"):
        # Небольшие акценты справа: читаются как кристаллические насечки.
        alpha = 110 if state == "normal" else 170 if state == "hover" else 80
        for offset in (0, 7):
            scaled_line(draw, [(width - 24 + offset, cut + 7), (width - 17 + offset, height - cut - 7)],
                        rgba(accent, alpha // 2), 1.0, scale)

    outline = chamfered_points(width, height, cut)
    scaled_points = [(x * scale, y * scale) for x, y in outline]
    draw.line(scaled_points + [scaled_points[0]], fill=rgba(border, 245 if state != "disabled" else 160),
              width=max(1, int(1.25 * scale)), joint="curve")
    # Акцентная полоса у левого края.
    accent_alpha = 255 if state != "disabled" else 120
    draw.rectangle([6 * scale, (cut + 7) * scale, 10 * scale, (height - cut - 7) * scale],
                   fill=rgba(accent, accent_alpha))
    draw.rectangle([6 * scale, (cut + 7) * scale, 8 * scale, (height - cut - 7) * scale],
                   fill=rgba(lighter(accent, 0.45), accent_alpha))
    # Верхний внутренний блик.
    scaled_line(draw, [(cut + 5, 3.0), (width - cut - 5, 3.0)], rgba(lighter(accent, 0.3), 48), 0.9, scale)
    detail.putalpha(ImageChops.multiply(detail.getchannel("A"), mask))
    layer = Image.alpha_composite(layer, detail)
    return layer.resize((width, height), Image.Resampling.LANCZOS)


def make_checkbox(checked: bool, state: str) -> Image.Image:
    scale = 4
    final = 24
    size = final * scale
    if state == "normal":
        top, bottom, border = (16, 30, 52), (9, 16, 30), (86, 198, 226)
    elif state == "hover":
        top, bottom, border = (22, 46, 72), (11, 22, 40), (144, 234, 255)
    elif state == "pressed":
        top, bottom, border = (8, 17, 30), (6, 11, 22), (46, 140, 168)
    else:
        top, bottom, border = (22, 26, 38), (14, 17, 27), (64, 80, 104)
    layer = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)
    accents = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    accent_draw = ImageDraw.Draw(accents)
    cut = 4
    points = [(cut * scale, 1 * scale), ((final - cut) * scale, 1 * scale), ((final - 1) * scale, cut * scale),
              ((final - 1) * scale, (final - cut) * scale), ((final - cut) * scale, (final - 1) * scale),
              (cut * scale, (final - 1) * scale), (1 * scale, (final - cut) * scale), (1 * scale, cut * scale)]
    if checked:
        fill_top, fill_bottom = (88, 230, 198), (20, 138, 122)
        draw.polygon(points, fill=rgba(fill_bottom, 255))
        top_points = [(cut * scale, 1 * scale), ((final - cut) * scale, 1 * scale),
                      ((final - 1) * scale, cut * scale), ((final - 1) * scale, (final * 0.45) * scale),
                      (cut * scale, (final * 0.45) * scale)]
        accent_draw.polygon(top_points, fill=rgba(fill_top, 160))
        border = (168, 255, 232) if state != "disabled" else (92, 120, 114)
        check = [(5.3, 12.2), (10.1, 17.0), (18.8, 6.8)]
        scaled_line(accent_draw, check, rgba((246, 255, 252), 255 if state != "disabled" else 160), 2.3, scale)
    else:
        draw.polygon(points, fill=rgba(bottom, 255))
        top_points = [(cut * scale, 1 * scale), ((final - cut) * scale, 1 * scale),
                      ((final - 1) * scale, cut * scale), ((final - 1) * scale, (final * 0.5) * scale),
                      (1 * scale, (final * 0.5) * scale), (1 * scale, cut * scale)]
        accent_draw.polygon(top_points, fill=rgba(top, 180))
        if state == "hover":
            accent_draw.line([(7 * scale, 12 * scale), (12 * scale, 17 * scale), (17 * scale, 9 * scale)],
                             fill=rgba(border, 110), width=max(1, int(1.1 * scale)), joint="curve")
    accent_draw.line(points + [points[0]], fill=rgba(border, 240 if state != "disabled" else 150),
                     width=max(1, int(1.15 * scale)), joint="curve")
    layer = Image.alpha_composite(layer, accents)
    return layer.resize((final, final), Image.Resampling.LANCZOS)


def make_backdrop() -> None:
    width, height = 1280, 720
    y, x = np.mgrid[0:height, 0:width].astype(np.float32)
    top = np.array([6, 10, 24], dtype=np.float32)
    bottom = np.array([15, 9, 34], dtype=np.float32)
    t = (y / (height - 1))[..., None]
    array = top * (1.0 - t) + bottom * t
    glows = [
        (285.0, 180.0, 540.0, 380.0, (24, 140, 164), 0.48),
        (1040.0, 590.0, 560.0, 420.0, (98, 44, 172), 0.44),
        (770.0, 120.0, 360.0, 260.0, (152, 54, 142), 0.20),
        (180.0, 650.0, 420.0, 260.0, (26, 78, 152), 0.22),
    ]
    for cx, cy, rx, ry, color, strength in glows:
        distance = ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2
        falloff = np.exp(-distance * 2.4) * strength
        array += falloff[..., None] * np.array(color, dtype=np.float32)
    rng = np.random.default_rng(7)
    array += rng.normal(0.0, 1.0, size=(height, width, 1)).astype(np.float32)
    rgba_array = np.empty((height, width, 4), dtype=np.uint8)
    rgba_array[..., :3] = np.clip(array, 0, 255).astype(np.uint8)
    rgba_array[..., 3] = 255
    image = Image.fromarray(rgba_array, "RGBA")

    # Тонкие дуги и ромбы создают ощущение стеклянного купола.
    overlay = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    draw = ImageDraw.Draw(overlay)
    draw.arc([60, 80, 620, 640], start=208, end=332, fill=(104, 210, 238, 24), width=2)
    draw.arc([120, 140, 560, 580], start=205, end=335, fill=(174, 132, 246, 20), width=1)
    draw.ellipse([950, 60, 1240, 350], outline=(128, 108, 238, 24), width=2)
    draw.ellipse([1005, 115, 1185, 295], outline=(84, 216, 238, 20), width=1)
    scaled_polygon(draw, [(1120, 24), (1168, 96), (1120, 168), (1072, 96)], None, (120, 220, 246, 48), 1)
    scaled_polygon(draw, [(1120, 58), (1148, 96), (1120, 134), (1092, 96)], None, (172, 134, 244, 36), 1)
    # Вертикальная разделительная линия между заголовком и панелью меню.
    draw.line([(744, 112), (744, 632)], fill=(112, 206, 236, 28), width=1)
    for yy in (112, 632):
        scaled_polygon(draw, [(744, yy - 4), (748, yy), (744, yy + 4), (740, yy)], (142, 230, 255, 120), None, 1)
    image = Image.alpha_composite(image, overlay)

    # Нижняя гранёная полоса: тёмные осколки с тонкой светящейся кромкой.
    shards = [
        ([(0, 720), (0, 610), (92, 552), (168, 642), (148, 720)], (8, 22, 42, 150), (88, 202, 232, 56)),
        ([(92, 552), (188, 506), (258, 600), (168, 642)], (12, 28, 56, 130), (140, 120, 242, 44)),
        ([(258, 600), (306, 688), (252, 720), (148, 720), (168, 642)], (10, 18, 38, 150), (88, 202, 232, 40)),
        ([(188, 506), (302, 478), (354, 566), (258, 600)], (16, 22, 52, 96), (108, 168, 238, 36)),
        ([(1016, 720), (1048, 636), (1120, 572), (1232, 610), (1280, 690), (1280, 720)], (13, 22, 46, 130), (126, 96, 224, 48)),
        ([(1120, 572), (1162, 502), (1254, 518), (1232, 610)], (20, 18, 50, 100), (104, 208, 236, 38)),
    ]
    for points, fill, outline in shards:
        overlay = Image.new("RGBA", (width, height), (0, 0, 0, 0))
        scaled_polygon(ImageDraw.Draw(overlay), points, fill, outline, 1)
        image = Image.alpha_composite(image, overlay)

    stars = random.Random(17)
    overlay = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    draw = ImageDraw.Draw(overlay)
    for _ in range(230):
        sx = stars.uniform(0, width)
        sy = stars.uniform(0, height)
        size = 1 if stars.random() < 0.82 else 2
        tone = stars.choice([(212, 242, 255), (162, 198, 255), (255, 226, 190), (206, 174, 255)])
        alpha = stars.randint(35, 135)
        draw.ellipse([sx, sy, sx + size, sy + size], fill=rgba(tone, alpha))
    for _ in range(16):
        sx = stars.uniform(40, width - 40)
        sy = stars.uniform(40, height - 80)
        arm = stars.uniform(3.0, 6.5)
        tone = stars.choice([(180, 238, 255), (232, 214, 255), (255, 234, 202)])
        draw.line([(sx - arm, sy), (sx + arm, sy)], fill=rgba(tone, 95), width=1)
        draw.line([(sx, sy - arm), (sx, sy + arm)], fill=rgba(tone, 95), width=1)
        draw.ellipse([sx - 1, sy - 1, sx + 1, sy + 1], fill=rgba(tone, 170))
    image = Image.alpha_composite(image, overlay)

    image.save(OUT / "backdrop.png")


def make_field() -> None:
    width, height = 800, 600
    y, x = np.mgrid[0:height, 0:width].astype(np.float32)
    top = np.array([7, 14, 30], dtype=np.float32)
    bottom = np.array([13, 10, 32], dtype=np.float32)
    t = (y / (height - 1))[..., None]
    array = top * (1.0 - t) + bottom * t
    for cx, cy, rx, ry, color, strength in [
        (400.0, 40.0, 360.0, 220.0, (22, 108, 148), 0.42),
        (110.0, 520.0, 340.0, 240.0, (76, 40, 146), 0.31),
        (700.0, 460.0, 260.0, 220.0, (24, 82, 140), 0.22),
    ]:
        distance = ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2
        array += (np.exp(-distance * 2.5) * strength)[..., None] * np.array(color, dtype=np.float32)
    rng = np.random.default_rng(11)
    array += rng.normal(0.0, 0.7, size=(height, width, 1)).astype(np.float32)
    rgba_array = np.empty((height, width, 4), dtype=np.uint8)
    rgba_array[..., :3] = np.clip(array, 0, 255).astype(np.uint8)
    rgba_array[..., 3] = 255
    image = Image.fromarray(rgba_array, "RGBA")
    overlay = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    draw = ImageDraw.Draw(overlay)

    # Сетка «витража»: тонкие линии, не спорящие с блоками.
    for gx in range(20, width - 19, 40):
        draw.line([(gx, 20), (gx, height - 20)], fill=(108, 202, 236, 15), width=1)
    for gy in range(20, height - 19, 40):
        draw.line([(20, gy), (width - 20, gy)], fill=(108, 202, 236, 15), width=1)
    for gx in range(20, width - 19, 120):
        draw.line([(gx, 20), (gx, height - 20)], fill=(112, 210, 244, 12), width=1)
    for gy in range(20, height - 19, 120):
        draw.line([(20, gy), (width - 20, gy)], fill=(112, 210, 244, 12), width=1)
    center = (400, 330)
    for radius in (86, 148, 222, 310):
        draw.ellipse([center[0] - radius, center[1] - radius, center[0] + radius, center[1] + radius],
                     outline=(112, 196, 238, 14), width=1)
    draw.line([(20, 330), (width - 20, 330)], fill=(112, 196, 238, 10), width=1)
    draw.line([(400, 20), (400, height - 20)], fill=(112, 196, 238, 10), width=1)
    for corner in ((20, 20), (width - 20, 20), (20, height - 20), (width - 20, height - 20)):
        draw.rectangle([corner[0] - 7, corner[1] - 7, corner[0] + 7, corner[1] + 7],
                       outline=(122, 218, 248, 46), width=1)
    draw.rectangle([20, 20, width - 21, height - 21], outline=(98, 184, 222, 56), width=1)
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
