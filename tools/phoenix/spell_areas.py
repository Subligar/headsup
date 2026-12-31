#!/usr/bin/env python3
"""Read the spells that hit a circle around their target from a Phoenix checkout into data/.

Usage: spell_areas.py SERVER_DIR OUT_DIR. data/spells.yaml gives an area spell an `aoe:` with a sphere (its origin and
radius in yalms) or a cone, and an `aoe_ability:` when a job ability changes the area. The server takes a sphere with no
ability as radial; only those around their target are kept, the radius in tenths of a yalm and the targets as the
server's target type bits. A loaded module's spells.yaml changes a spell's fields in one line, `key: {field: value}`;
its `aoe: null` makes the spell single target, and its `aoe_ability` and `targets` replace the spell's.
"""
import pathlib
import re
import sys

SECTION = 'spells:'
TENTHS = 10


class SpellAreaDataError(ValueError):
    pass


def parse_target_types(text: str) -> dict:
    types = dict((name, int(value, 16)) for name, value in re.findall(r'^\s+([a-z_]+):\s+(0x[0-9A-Fa-f]+)', text, re.M))
    if not types:
        raise SpellAreaDataError('target_type.yaml lists no target types')
    return types


def parse_overrides(text: str, name: str) -> dict:
    """The area fields each spell's line changes, by spell key: aoe (only null), aoe_ability and targets."""
    overrides = {}
    one_line = re.compile(r'^  ([a-z0-9_]+):\s*\{(.*)\}\s*(?:#.*)?$')
    for line in text.splitlines():
        if re.search(r'\b(aoe|aoe_ability|targets):', line.split('#', 1)[0]) and not one_line.match(line):
            raise SpellAreaDataError(f'{name} changes a spell area in a form this reader does not merge: {line.strip()}')
    for key, fields in (m.groups() for m in map(one_line.match, text.splitlines()) if m):
        area = re.search(r'\baoe:\s*([^,}]+)', fields)
        if area and area.group(1).strip() != 'null':
            raise SpellAreaDataError(f'{name} gives {key} an area of its own, which this reader does not merge')
        ability = re.search(r'\baoe_ability:\s*([^,}]+)', fields)
        targets = re.search(r'\btargets:\s*\[([^\]]*)\]', fields)
        change = {}
        if area:
            change['aoe'] = None
        if ability:
            change['aoe_ability'] = ability.group(1).strip()
        if targets:
            change['targets'] = targets.group(1)
        if change:
            overrides.setdefault(key, {}).update(change)
    return overrides


def parse_areas(text: str, target_types: dict, overrides: dict | None = None) -> list:
    """(spell, radius in tenths, target bits) for each spell with a circle around its target, in spell order."""
    overrides = overrides or {}
    if f'\n{SECTION}\n' not in f'\n{text}':
        raise SpellAreaDataError(f'spells.yaml has no {SECTION} section')
    body = f'\n{text}'.split(f'\n{SECTION}\n', 1)[1]
    rows = []
    for key, block in re.findall(r'^  ([a-z0-9_]+):\n((?:(?:    .*)?\n)*)', body + '\n', re.M):
        change = overrides.get(key, {})
        ability = change.get('aoe_ability', 'null' if re.search(r'^    aoe_ability:', block, re.M) is None else 'set')
        if 'aoe' in change or not re.search(r'^    aoe:', block, re.M) or ability != 'null':
            continue
        spell = re.search(r'^    id:\s*(\d+)', block, re.M)
        sphere = re.search(r'sphere:\s*\{\s*origin:\s*(\w+),\s*radius:\s*([\d.]+)\s*\}', block)
        if spell is None or (sphere is None and 'cone:' not in block):
            raise SpellAreaDataError(f'spells.yaml gives {key} an area HeadsUp cannot read')
        if sphere is None or sphere.group(1) != 'target' or float(sphere.group(2)) <= 0:
            continue
        targets = re.search(r'^    targets:\s*\[([^\]]*)\]', block, re.M)
        listed = change.get('targets', targets.group(1) if targets else '')
        bits = 0
        for name in (t.strip() for t in listed.split(',') if t.strip()):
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
    overrides = {}
    for path in loaded_overrides(server):
        for key, change in parse_overrides(path.read_text(encoding='utf-8'), str(path.relative_to(server))).items():
            overrides.setdefault(key, {}).update(change)
    target_types = parse_target_types((server / 'data' / 'enums' / 'target_type.yaml').read_text(encoding='utf-8'))
    return parse_areas((server / 'data' / 'spells.yaml').read_text(encoding='utf-8'), target_types, overrides)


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
