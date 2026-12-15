#!/usr/bin/env python3
"""Read the spells that hit a circle around their target from a Phoenix checkout into data/.

Usage: spell_areas.py SERVER_DIR OUT_DIR. data/spells.yaml gives an area spell an `aoe:` with a sphere (its origin and
radius in yalms) or a cone, and an `aoe_ability:` when a job ability changes the area. The server takes a sphere with no
ability as radial; only those around their target are kept, the radius in tenths of a yalm and the targets as the
server's target type bits.
"""
import pathlib
import re
import sys

SECTION = 'spells:'
TENTHS = 10
AREA_FIELDS = ('aoe:', 'aoe_ability:', 'targets:')


class SpellAreaDataError(ValueError):
    pass


def parse_target_types(text: str) -> dict:
    types = dict((name, int(value, 16)) for name, value in re.findall(r'^\s+([a-z_]+):\s+(0x[0-9A-Fa-f]+)', text, re.M))
    if not types:
        raise SpellAreaDataError('target_type.yaml lists no target types')
    return types


def parse_areas(text: str, target_types: dict) -> list:
    """(spell, radius in tenths, target bits) for each spell with a circle around its target, in spell order."""
    if f'\n{SECTION}\n' not in f'\n{text}':
        raise SpellAreaDataError(f'spells.yaml has no {SECTION} section')
    body = f'\n{text}'.split(f'\n{SECTION}\n', 1)[1]
    rows = []
    for key, block in re.findall(r'^  ([a-z0-9_]+):\n((?:(?:    .*)?\n)*)', body + '\n', re.M):
        if not re.search(r'^    aoe:', block, re.M) or re.search(r'^    aoe_ability:', block, re.M):
            continue
        spell = re.search(r'^    id:\s*(\d+)', block, re.M)
        sphere = re.search(r'sphere:\s*\{\s*origin:\s*(\w+),\s*radius:\s*([\d.]+)\s*\}', block)
        if spell is None or (sphere is None and 'cone:' not in block):
            raise SpellAreaDataError(f'spells.yaml gives {key} an area HeadsUp cannot read')
        if sphere is None or sphere.group(1) != 'target' or float(sphere.group(2)) <= 0:
            continue
        targets = re.search(r'^    targets:\s*\[([^\]]*)\]', block, re.M)
        bits = 0
        for name in (t.strip() for t in (targets.group(1) if targets else '').split(',') if t.strip()):
            if name not in target_types:
                raise SpellAreaDataError(f'spells.yaml gives {key} the target {name}, which target_type.yaml lacks')
            bits |= target_types[name]
        rows.append((int(spell.group(1)), round(float(sphere.group(2)) * TENTHS), bits))
    if not rows:
        raise SpellAreaDataError('spells.yaml has no spell with a circle around its target')
    return sorted(rows)


def loaded_overrides(server: pathlib.Path) -> list:
    """The spells.yaml of each data module modules/init.txt loads."""
    lines = (server / 'modules' / 'init.txt').read_text(encoding='utf-8').splitlines()
    folders = [line.strip().rstrip('/') for line in lines if line.strip() and not line.startswith('#')]
    return [server / 'modules' / f / 'spells.yaml' for f in folders if (server / 'modules' / f / 'spells.yaml').is_file()]


def build(server: pathlib.Path) -> list:
    # shortcut: a module that changes an area is refused, not merged; merge its fields over the spell's when one does.
    for path in loaded_overrides(server):
        if any(re.search(rf'\b{field}', path.read_text(encoding='utf-8')) for field in AREA_FIELDS):
            raise SpellAreaDataError(f'{path.relative_to(server)} changes a spell area, which this reader does not merge')
    target_types = parse_target_types((server / 'data' / 'enums' / 'target_type.yaml').read_text(encoding='utf-8'))
    return parse_areas((server / 'data' / 'spells.yaml').read_text(encoding='utf-8'), target_types)


def write(out: pathlib.Path, rows) -> None:
    out.mkdir(parents=True, exist_ok=True)
    lines = ['spell\tradius\ttargets'] + [f'{spell}\t{radius}\t{targets}' for spell, radius, targets in rows]
    (out / 'phoenix_spell_areas.tsv').write_text('\n'.join(lines) + '\n', encoding='utf-8')


def main(argv) -> int:
    if len(argv) != 3:
        print('usage: spell_areas.py SERVER_DIR OUT_DIR', file=sys.stderr)
        return 2
    try:
        rows = build(pathlib.Path(argv[1]))
    except (OSError, SpellAreaDataError) as error:
        print(f'spell areas: {error}', file=sys.stderr)
        return 1
    write(pathlib.Path(argv[2]), rows)
    print(f'spell areas: {len(rows)} spells -> {argv[2]}')
    return 0


if __name__ == '__main__':
    raise SystemExit(main(sys.argv))
