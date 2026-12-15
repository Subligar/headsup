#!/usr/bin/env python3
"""Read title names from a Phoenix checkout into data/.

Usage: titles.py SERVER_DIR OUT_DIR. Phoenix keeps each title under data/enums/title.yaml's values as
`identifier: number # name`, the comment holding the game's own name, apostrophes and stars included.
"""
import pathlib
import re
import sys

NO_TITLE = 0  # "N/A": no title


class TitleDataError(ValueError):
    pass


def parse_titles(text: str) -> list:
    rows, seen = [], set()
    values = re.split(r'^values:\s*$', text, maxsplit=1, flags=re.M)
    for identifier, value, name in re.findall(r'^\s+([A-Za-z0-9_]+):\s*([^\s#]+)[ \t]*(?:#[ \t]*(.*?))?[ \t]*$',
                                              values[-1] if len(values) > 1 else '', re.M):
        if not value.isdigit():
            raise TitleDataError(f'title.yaml gives {identifier} {value}, not a number')
        if not name:
            raise TitleDataError(f'title.yaml gives {identifier} no name')
        title = int(value)
        if title == NO_TITLE:
            continue
        if title in seen:
            raise TitleDataError(f'title.yaml gives title {title} again, to {identifier}')
        seen.add(title)
        rows.append((title, name))
    if not rows:
        raise TitleDataError('title.yaml lists no titles')
    return sorted(rows)


def build(server: pathlib.Path) -> list:
    return parse_titles((server / 'data' / 'enums' / 'title.yaml').read_text(encoding='utf-8'))


def write(out: pathlib.Path, rows) -> None:
    out.mkdir(parents=True, exist_ok=True)
    lines = ['id\tname'] + [f'{title}\t{name}' for title, name in rows]
    (out / 'phoenix_titles.tsv').write_text('\n'.join(lines) + '\n', encoding='utf-8')


def main(argv) -> int:
    if len(argv) != 3:
        print('usage: titles.py SERVER_DIR OUT_DIR', file=sys.stderr)
        return 2
    try:
        rows = build(pathlib.Path(argv[1]))
    except (OSError, TitleDataError) as error:
        print(f'titles: {error}', file=sys.stderr)
        return 1
    write(pathlib.Path(argv[2]), rows)
    print(f'titles: {len(rows)} titles -> {argv[2]}')
    return 0


if __name__ == '__main__':
    raise SystemExit(main(sys.argv))
