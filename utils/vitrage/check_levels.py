"""Проверка файла уровней демо VITRAGE.

Запуск из любой папки:
    python utils/vitrage/check_levels.py [файл_уровней]

Проверяет структуру, ширину строк, допустимые символы, диапазон скорости,
наличие разрушаемых блоков и то, что каждый блок достижим снизу, если не считать
препятствием разрушаемые блоки и пустые клетки (опоры остаются стенами).
"""

from __future__ import annotations

import sys
from collections import deque
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[2]
DEFAULT_LEVELS = PROJECT / "assets" / "vitrage" / "levels.txt"

COLUMNS = 12
MAX_ROWS = 12
LEVEL_COUNT = 10
MIN_SPEED = 300.0
MAX_SPEED = 800.0
SYMBOLS = set(".abcxg#")
DESTRUCTIBLE = set("abcxg")
SYMBOL_NAMES = {
    "a": "кристалл",
    "b": "упрочнённый",
    "c": "ядро",
    "x": "взрывной",
    "g": "дар",
    "#": "опора",
}
HIT_POINTS = {"a": 1, "b": 2, "c": 3, "x": 1, "g": 1}
HIT_SCORE = {"a": 100, "b": 80, "c": 90, "x": 120, "g": 100}


def skip(line: str) -> bool:
    value = line.strip()
    return not value or value.startswith("//") or value.startswith("#")


def reachable_blocks(rows: list[str]) -> set[tuple[int, int]]:
    """Клетки разрушаемых блоков, достижимые снизу через не-опоры."""
    height = len(rows)
    queue: deque[tuple[int, int]] = deque()
    seen: set[tuple[int, int]] = set()
    for column in range(COLUMNS):
        queue.append((column, height))
        seen.add((column, height))
    reachable: set[tuple[int, int]] = set()
    while queue:
        x, y = queue.popleft()
        for nx, ny in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
            if not (0 <= nx < COLUMNS and 0 <= ny < height) or (nx, ny) in seen:
                continue
            if rows[ny][nx] == "#":
                continue
            seen.add((nx, ny))
            if nx == x and ny == y:
                continue
            if rows[ny][nx] in DESTRUCTIBLE:
                reachable.add((nx, ny))
            queue.append((nx, ny))
    return reachable


def parse(text: str, problems: list[str]):
    lines = text.splitlines()
    index = 0
    levels = []
    expected = 1

    def fail(message: str):
        problems.append(message)

    while index < len(lines):
        if skip(lines[index]):
            index += 1
            continue
        header_line = index + 1
        header = lines[index].strip()
        if not header.startswith("level "):
            fail(f"строка {header_line}: ожидается 'level N'")
            break
        try:
            number = int(header[6:])
        except ValueError:
            fail(f"строка {header_line}: номер уровня не целое число")
            break
        if number != expected or number > LEVEL_COUNT:
            fail(f"строка {header_line}: номер {number}, ожидается {expected}")
            break
        index += 1
        while index < len(lines) and skip(lines[index]):
            index += 1
        if index >= len(lines):
            fail(f"уровень {number}: нет строки speed")
            break
        speed_line = index + 1
        speed_text = lines[index].strip()
        if not speed_text.startswith("speed "):
            fail(f"строка {speed_line}: ожидается 'speed X'")
            break
        try:
            speed = float(speed_text[6:])
        except ValueError:
            fail(f"строка {speed_line}: скорость не число")
            break
        if not (MIN_SPEED <= speed <= MAX_SPEED):
            fail(f"строка {speed_line}: скорость {speed} вне диапазона")
        index += 1
        while index < len(lines) and skip(lines[index]):
            index += 1
        if index >= len(lines) or lines[index].strip() != "rows":
            fail(f"уровень {number}: нет строки rows")
            break
        index += 1
        rows = []
        finished = False
        while index < len(lines):
            row = lines[index]
            if row == "end":
                finished = True
                index += 1
                break
            if len(row) != COLUMNS:
                fail(f"строка {index + 1}: ширина {len(row)}, нужна {COLUMNS}")
            bad = [symbol for symbol in row if symbol not in SYMBOLS]
            if bad:
                fail(f"строка {index + 1}: недопустимые символы {sorted(set(bad))}")
            rows.append(row)
            if len(rows) > MAX_ROWS:
                fail(f"уровень {number}: больше {MAX_ROWS} строк")
                break
            index += 1
        if not finished:
            fail(f"уровень {number}: нет строки end")
            break
        if not rows:
            fail(f"уровень {number}: нет раскладки")
        if not any(symbol in DESTRUCTIBLE for row in rows for symbol in row):
            fail(f"уровень {number}: нет разрушаемых блоков")
        if all(len(row) == COLUMNS for row in rows):
            reachable = reachable_blocks(rows)
            for y, row in enumerate(rows):
                for x, symbol in enumerate(row):
                    if symbol in DESTRUCTIBLE and (x, y) not in reachable:
                        fail(f"уровень {number}: блок '{symbol}' ({x},{y}) отрезан опорами")
        levels.append({"number": number, "speed": speed, "rows": rows})
        expected += 1

    if len(levels) != LEVEL_COUNT:
        fail(f"нужно ровно {LEVEL_COUNT} уровней, найдено {len(levels)}")
    return levels


def report(levels) -> None:
    print(f"{'ур.':>3} {'скор.':>6} {'строк':>5} {'блоков':>6} {'целей':>5} {'HP':>4} "
          f"{'очки*':>6}  состав")
    for level in levels:
        rows = level["rows"]
        counts = {symbol: 0 for symbol in SYMBOLS}
        for row in rows:
            for symbol in row:
                if symbol in counts:
                    counts[symbol] += 1
        targets = sum(counts[symbol] for symbol in DESTRUCTIBLE)
        hp = sum(counts[symbol] * HIT_POINTS[symbol] for symbol in DESTRUCTIBLE)
        score = sum(counts[symbol] * HIT_POINTS[symbol] * HIT_SCORE[symbol] for symbol in DESTRUCTIBLE)
        blocks = sum(counts.values())
        composition = " ".join(
            f"{SYMBOL_NAMES[symbol]}={counts[symbol]}"
            for symbol in "abcxg#"
            if counts[symbol]
        )
        print(f"{level['number']:>3} {level['speed']:>6.1f} {len(rows):>5} {blocks:>6} "
              f"{targets:>5} {hp:>4} {score:>6}  {composition}")


def main() -> int:
    path = Path(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_LEVELS
    text = path.read_text(encoding="utf-8")
    problems: list[str] = []
    levels = parse(text, problems)
    report(levels)
    if problems:
        print("\nПроблемы:")
        for problem in problems:
            print(" -", problem)
        return 1
    print("\nСтруктура уровней в порядке.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
