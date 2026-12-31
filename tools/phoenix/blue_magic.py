#!/usr/bin/env python3
"""Read which TP moves teach which blue magic from a Phoenix checkout into data/phoenix_blue_magic.tsv.

Usage: blue_magic.py SERVER_DIR OUT_DIR. Each blue spell in data/spells.yaml names the mob skills a blue mage learns it
from (`blue_magic: learned_from:`), by their keys in data/mob_skills.yaml. A skill that teaches two spells keeps the
lower one.
"""
import pathlib
import re
import sys

ENTRY = re.compile(r'^  ([a-z0-9_]+):\n((?:(?:    .*)?\n)*)', re.MULTILINE)


class BlueMagicError(ValueError):
    pass


def ids(text: str) -> dict:
    """Each entry's id, by key."""
    found = {}
    for key, block in ENTRY.findall(text + '\n'):
        number = re.search(r'^    id:\s*(\d+)', block, re.MULTILINE)
        if number:
            found[key] = int(number.group(1))
    return found


def parse(spells_text: str, skills_text: str) -> dict:
    """Each skill's spell, by skill."""
    skill_ids, spells = ids(skills_text), {}
    for key, block in ENTRY.findall(spells_text + '\n'):
        learned = re.search(r'^      learned_from:\s*\[([^\]]*)\]', block, re.MULTILINE)
        number = re.search(r'^    id:\s*(\d+)', block, re.MULTILINE)
        if learned is None or number is None:
            continue
        for name in (n.strip() for n in learned.group(1).split(',') if n.strip()):
            if name not in skill_ids:
                raise BlueMagicError(f'spells.yaml teaches {key} from {name}, which mob_skills.yaml does not list')
            skill = skill_ids[name]
            spells[skill] = min(int(number.group(1)), spells.get(skill, int(number.group(1))))
    if not spells:
        raise BlueMagicError('spells.yaml lists no blue magic')
    return spells


def write(out: pathlib.Path, spells: dict) -> None:
    out.mkdir(parents=True, exist_ok=True)
    rows = ['skill\tspell'] + [f'{skill}\t{spell}' for skill, spell in sorted(spells.items())]
    (out / 'phoenix_blue_magic.tsv').write_text('\n'.join(rows) + '\n', encoding='utf-8')


def main(argv) -> int:
    if len(argv) != 3:
        print('usage: blue_magic.py SERVER_DIR OUT_DIR', file=sys.stderr)
        return 2
    try:
        data = pathlib.Path(argv[1]) / 'data'
        spells = parse((data / 'spells.yaml').read_text(encoding='utf-8'),
                       (data / 'mob_skills.yaml').read_text(encoding='utf-8'))
    except (OSError, BlueMagicError) as error:
        print(f'blue_magic: {error}', file=sys.stderr)
        return 1
    write(pathlib.Path(argv[2]), spells)
    print(f'blue magic: {len(spells)} TP moves -> {argv[2]}')
    return 0


if __name__ == '__main__':
    raise SystemExit(main(sys.argv))
