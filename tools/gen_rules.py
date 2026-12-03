#!/usr/bin/env python3
"""Generate src/generated/phoenix_rules.h from data/phoenix_rules.json (written by tools/phoenix/refresh.sh).

This file owns the JSON's format. Every value is what Phoenix's map server loaded: the base experience table that
charutils::GetBaseExp reads, the difficulty curve and Incredibly Easy Prey rule of charutils::CheckMob, the
animations CBattleEntity::isSitting counts as sitting, and the tables xi.experiencePoints.calculate reads: the EXP each
level needs, the per-monster caps, the chain windows and multipliers, and the party's shares with and without Signet.
"""
import json
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import gen_mobdata  # noqa: E402

RULES_NAME = 'phoenix_rules.json'
KEYS = ['firstDifference', 'baseExp', 'difficulty', 'incrediblyEasyPrey', 'sittingAnimations', 'expToNext', 'expCaps',
        'chainBrackets', 'chainMultipliers', 'partyShare', 'partyShareSignet']
# Phoenix's EMobDifficulty in order; the plugin's Con has the same names.
CONS = ['TooWeak', 'IncrediblyEasyPrey', 'EasyPrey', 'DecentChallenge', 'EvenMatch', 'Tough', 'VeryTough',
        'IncrediblyTough']
LEVEL_BRACKETS = 20  # GetBaseExp's player levels 1-5 to 96-100
MAX_EXP = 0xFFFF
MAX_LEVEL = 0xFFFF
MAX_ANIMATION = 0xFF
MAX_TO_NEXT = 0xFFFFFFFF
MAX_SECONDS = 0xFFFF
CHAIN_STEPS = 5  # xi.experiencePoints.chainWindows' windows a bracket
ALLIANCE = 18  # getExperienceShare's party sizes, 1 to 18

DataError = gen_mobdata.DataError


def whole(value, lo, hi, what):
    if type(value) is not int or not lo <= value <= hi:
        raise DataError(f'{what} must be a whole number from {lo} to {hi}, got {value!r}')
    return value


def numbers(values, count, what):
    if not isinstance(values, list) or count is not None and len(values) != count:
        raise DataError(f'{what} must have {count} shares')
    if not values:
        raise DataError(f'{what} is empty')
    if any(type(v) not in (int, float) or not v > 0 for v in values):
        raise DataError(f'{what} must be numbers above 0')
    return values


def entries(values, keys, what, kind):
    if not isinstance(values, list) or not values:
        raise DataError(f'{what} is empty')
    for n, entry in enumerate(values):
        if not isinstance(entry, dict) or sorted(entry) != sorted(keys):
            raise DataError(f'{what} {kind} {n} must have ' + ' and '.join(keys))
    return values


def parse_exp(rules, source):
    to_next = rules['expToNext']
    if not isinstance(to_next, list) or not to_next:
        raise DataError(f'{source}: expToNext is empty')
    for value in to_next:
        whole(value, 0, MAX_TO_NEXT, f'{source}: expToNext')
    for n, cap in enumerate(entries(rules['expCaps'], ['maxLevel', 'cap'], f'{source}: expCaps', 'cap')):
        whole(cap['maxLevel'], 0, MAX_LEVEL, f'{source}: expCaps cap {n} maxLevel')
        whole(cap['cap'], 0, MAX_TO_NEXT, f'{source}: expCaps cap {n}')
    brackets = entries(rules['chainBrackets'], ['maxLevel', 'start', 'windows'], f'{source}: chainBrackets', 'bracket')
    for n, bracket in enumerate(brackets):
        whole(bracket['maxLevel'], 0, MAX_LEVEL, f'{source}: chainBrackets bracket {n} maxLevel')
        whole(bracket['start'], 0, MAX_SECONDS, f'{source}: chainBrackets bracket {n} start')
        if not isinstance(bracket['windows'], list) or len(bracket['windows']) != CHAIN_STEPS:
            raise DataError(f'{source}: chainBrackets bracket {n} must have {CHAIN_STEPS} windows')
        for window in bracket['windows']:
            whole(window, 0, MAX_SECONDS, f'{source}: chainBrackets bracket {n} window')
    numbers(rules['chainMultipliers'], None, f'{source}: chainMultipliers')
    numbers(rules['partyShare'], ALLIANCE, f'{source}: partyShare')
    numbers(rules['partyShareSignet'], ALLIANCE, f'{source}: partyShareSignet')


def parse(text: str, source: str = RULES_NAME):
    try:
        rules = json.loads(text)
    except json.JSONDecodeError as error:
        raise DataError(f'{source}: not JSON ({error})') from error
    if not isinstance(rules, dict) or sorted(rules) != sorted(KEYS):
        raise DataError(f'{source}: expected the keys ' + ' '.join(KEYS))
    whole(rules['firstDifference'], -MAX_EXP, MAX_EXP, f'{source}: firstDifference')
    rows = rules['baseExp']
    if not isinstance(rows, list) or not rows:
        raise DataError(f'{source}: baseExp has no rows')
    for n, row in enumerate(rows):
        if not isinstance(row, list) or len(row) != LEVEL_BRACKETS:
            raise DataError(f'{source}: baseExp row {n} must have {LEVEL_BRACKETS} columns')
        for value in row:
            whole(value, 0, MAX_EXP, f'{source}: baseExp row {n}')
    steps = rules['difficulty']
    if not isinstance(steps, list) or not steps:
        raise DataError(f'{source}: difficulty has no steps')
    for n, step in enumerate(steps):
        if not isinstance(step, dict) or sorted(step) != ['con', 'minExp'] or step['con'] not in CONS:
            raise DataError(f'{source}: difficulty step {n} must be a minExp and one of ' + ' '.join(CONS))
        whole(step['minExp'], 0, MAX_EXP, f'{source}: difficulty step {n} minExp')
    prey = rules['incrediblyEasyPrey']
    if not isinstance(prey, dict) or sorted(prey) != ['minExp', 'minLevel']:
        raise DataError(f'{source}: incrediblyEasyPrey must have minLevel and minExp')
    whole(prey['minLevel'], 0, MAX_LEVEL, f'{source}: incrediblyEasyPrey minLevel')
    whole(prey['minExp'], 0, MAX_EXP, f'{source}: incrediblyEasyPrey minExp')
    animations = rules['sittingAnimations']
    if not isinstance(animations, list) or not animations:
        raise DataError(f'{source}: sittingAnimations is empty')
    for animation in animations:
        whole(animation, 0, MAX_ANIMATION, f'{source}: a sitting animation')
    if animations != sorted(set(animations)):
        raise DataError(f'{source}: sittingAnimations must be strictly increasing')
    parse_exp(rules, source)
    return rules


def format_rules(rules) -> str:
    """The JSON with a row per line, so a refresh's diff shows which values moved."""
    def rows(items):
        return ',\n'.join('    ' + json.dumps(item) for item in items)
    return (f'{{\n  "firstDifference": {rules["firstDifference"]},\n'
            f'  "baseExp": [\n{rows(rules["baseExp"])}\n  ],\n'
            f'  "difficulty": [\n{rows(rules["difficulty"])}\n  ],\n'
            f'  "incrediblyEasyPrey": {json.dumps(rules["incrediblyEasyPrey"])},\n'
            f'  "sittingAnimations": {json.dumps(rules["sittingAnimations"])},\n'
            f'  "expToNext": {json.dumps(rules["expToNext"])},\n'
            f'  "expCaps": [\n{rows(rules["expCaps"])}\n  ],\n'
            f'  "chainBrackets": [\n{rows(rules["chainBrackets"])}\n  ],\n'
            f'  "chainMultipliers": {json.dumps(rules["chainMultipliers"])},\n'
            f'  "partyShare": {json.dumps(rules["partyShare"])},\n'
            f'  "partyShareSignet": {json.dumps(rules["partyShareSignet"])}\n}}\n')


def generate(rules, commit: str) -> str:
    prey = rules['incrediblyEasyPrey']
    lines = [f'// Generated by tools/gen_rules.py from data/{RULES_NAME} (Phoenix {commit}). Do not edit.',
             '#pragma once', '', '#include "con.h"', '', '#include <cstdint>', '', 'namespace headsup', '{',
             '    // Base experience by level difference (mob - player) from kFirstDifference, a column per five player '
             'levels.',
             f'    constexpr int kFirstDifference = {rules["firstDifference"]};',
             f'    constexpr uint16_t kBaseExp[{len(rules["baseExp"])}][{LEVEL_BRACKETS}] = {{']
    lines += ['        {' + ', '.join(str(v) for v in row) + '},' for row in rules['baseExp']]
    lines += ['    };', '',
              '    // /check: the first step whose experience the mob gives reaches minExp, hardest first.',
              '    struct DifficultyStep', '    {', '        uint32_t minExp;', '        Con con;', '    };',
              '    constexpr DifficultyStep kDifficulty[] = {']
    lines += [f'        {{{step["minExp"]}, Con::{step["con"]}}},' for step in rules['difficulty']]
    lines += ['    };', '',
              '    // Below the curve: Incredibly Easy Prey from a mob of at least this level giving at least this '
              'experience.',
              f'    constexpr int kIncrediblyEasyPreyMinLevel    = {prey["minLevel"]};',
              f'    constexpr uint32_t kIncrediblyEasyPreyMinExp = {prey["minExp"]};', '',
              '    // The animations that let a Too Weak aggressive mob aggro.',
              '    constexpr uint32_t kSittingAnimations[] = {' + ', '.join(str(a) for a in rules['sittingAnimations'])
              + '};', '',
              '    // The EXP to the next level, by level (experience.yaml).',
              '    constexpr uint32_t kExpToNext[] = {' + ', '.join(str(v) for v in rules['expToNext']) + '};', '',
              '    // xi.experiencePoints.calculate\'s tables, as live\'s modules leave them: the cap on one kill\'s EXP by '
              'your level,',
              '    // the chain\'s seconds by the mob\'s level, the chain\'s multipliers and the party\'s share by '
              'members in range.',
              '    struct ExpCap', '    {', '        int maxLevel;', '        uint32_t cap;', '    };',
              '    constexpr ExpCap kExpCaps[] = {']
    lines += [f'        {{{cap["maxLevel"]}, {cap["cap"]}}},' for cap in rules['expCaps']]
    lines += ['    };', f'    constexpr int kChainSteps = {CHAIN_STEPS};',
              '    struct ChainBracket', '    {', '        int maxLevel;', '        int start;',
              '        int windows[kChainSteps];', '    };', '    constexpr ChainBracket kChainBrackets[] = {']
    lines += [f'        {{{b["maxLevel"]}, {b["start"]}, {{' + ', '.join(str(w) for w in b['windows']) + '}},'
              for b in rules['chainBrackets']]
    lines += ['    };',
              '    constexpr double kChainMultipliers[] = {' + ', '.join(repr(float(v)) for v in rules['chainMultipliers'])
              + '};',
              '    constexpr double kPartyShare[] = {' + ', '.join(repr(float(v)) for v in rules['partyShare']) + '};',
              '    constexpr double kPartyShareSignet[] = {' + ', '.join(repr(float(v)) for v in rules['partyShareSignet'])
              + '};', '}', '']
    return '\n'.join(lines)


def main() -> int:
    root = pathlib.Path(__file__).resolve().parent.parent
    path = root / 'data' / RULES_NAME
    try:
        rules = parse(path.read_text(encoding='utf-8'), str(path))
        text = generate(rules, gen_mobdata.read_commit(root / 'data' / gen_mobdata.META_NAME))
    except DataError as error:
        print(f'gen_rules: {error}', file=sys.stderr)
        return 1
    generated = root / 'src' / 'generated'
    generated.mkdir(parents=True, exist_ok=True)
    (generated / 'phoenix_rules.h').write_text(text, encoding='utf-8')
    print(f'rules: {len(rules["baseExp"])} experience rows, {len(rules["difficulty"])} difficulty steps -> {generated}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
