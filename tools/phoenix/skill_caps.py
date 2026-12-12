#!/usr/bin/env python3
"""Read each job's skill ranks and the cap each rank reaches at every level from a Phoenix checkout into data/.

Usage: skill_caps.py SERVER_DIR OUT_DIR. data/skills.yaml names skills, jobs and ranks; data/enums gives their ids.
"""
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from zones import parse_zone_ids as parse_enum  # noqa: E402

ROW = re.compile(r'^    ([a-z0-9_]+):\s*\{([^}]*)\}', re.M)
PAIR = re.compile(r'([a-z0-9_]+):\s*([a-z0-9_]+)')


class SkillCapDataError(ValueError):
    pass


def id_of(ids: dict, name: str, kind: str) -> int:
    if name not in ids:
        raise SkillCapDataError(f'skills.yaml names {kind} {name}, which its enum does not list')
    return ids[name]


def parse_skills(text: str, skills: dict, jobs: dict, ranks: dict) -> tuple:
    """(skill, job, rank) rows by skill and job, and (level, cap of rank 1, cap of rank 2, ...) rows by level."""
    ranks_part, _, caps_part = text.partition('\n  caps:\n')
    if not caps_part:
        raise SkillCapDataError('skills.yaml has no caps section')
    rank_rows = []
    for skill, pairs in ROW.findall(ranks_part):
        for job, rank in PAIR.findall(pairs):
            rank_rows.append((id_of(skills, skill, 'skill'), id_of(jobs, job, 'job'), id_of(ranks, rank, 'rank')))
    columns = sorted(value for value in ranks.values() if value > 0)
    if columns != list(range(1, len(columns) + 1)):
        raise SkillCapDataError(f'skill_rank.yaml numbers its ranks {columns}, not 1 up')
    cap_rows = []
    for level, pairs in ROW.findall(caps_part):
        if int(level) != len(cap_rows) + 1:
            raise SkillCapDataError(f'skills.yaml gives level {level} caps with no level {len(cap_rows) + 1}')
        caps = {id_of(ranks, rank, 'rank'): int(cap) for rank, cap in PAIR.findall(pairs)}
        missing = [name for name, value in ranks.items() if value > 0 and value not in caps]
        if missing:
            raise SkillCapDataError(f'skills.yaml gives level {level} no cap for ' + ', '.join(missing))
        cap_rows.append((int(level), *(caps[rank] for rank in columns)))
    if not rank_rows or not cap_rows:
        raise SkillCapDataError('skills.yaml lists no ranks or no caps')
    return sorted(rank_rows), cap_rows


def build(server: pathlib.Path) -> tuple:
    def read(name: str) -> str:
        return (server / 'data' / name).read_text(encoding='utf-8')

    return parse_skills(read('skills.yaml'), parse_enum(read('enums/skill_type.yaml')),
                        parse_enum(read('enums/job.yaml')), parse_enum(read('enums/skill_rank.yaml')))


def write(out: pathlib.Path, ranks, caps) -> None:
    out.mkdir(parents=True, exist_ok=True)
    lines = ['skill\tjob\trank'] + ['\t'.join(map(str, row)) for row in ranks]
    (out / 'phoenix_skill_ranks.tsv').write_text('\n'.join(lines) + '\n', encoding='utf-8')
    header = 'level\t' + '\t'.join(str(rank) for rank in range(1, len(caps[0])))
    lines = [header] + ['\t'.join(map(str, row)) for row in caps]
    (out / 'phoenix_skill_caps.tsv').write_text('\n'.join(lines) + '\n', encoding='utf-8')


def main(argv) -> int:
    if len(argv) != 3:
        print('usage: skill_caps.py SERVER_DIR OUT_DIR', file=sys.stderr)
        return 2
    try:
        ranks, caps = build(pathlib.Path(argv[1]))
    except (OSError, SkillCapDataError) as error:
        print(f'skill caps: {error}', file=sys.stderr)
        return 1
    write(pathlib.Path(argv[2]), ranks, caps)
    print(f'skill caps: {len(ranks)} ranks, {len(caps)} levels -> {argv[2]}')
    return 0


if __name__ == '__main__':
    raise SystemExit(main(sys.argv))
