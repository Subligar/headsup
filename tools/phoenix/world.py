#!/usr/bin/env python3
"""Read the ships' schedules and docks, the ways between zones and the guild shops' hours from a Phoenix checkout into
data/.

Usage: world.py SERVER_DIR OUT_DIR. A ship's runs are in the transport block of data/zones/<zone>/zone.yaml, timed in
Earth seconds since the Vana'diel epoch; a run with a door carries passengers, who board inside its boundary, a box
in scripts/zones/<Zone>/Zone.lua. The zonelines block of the same file has each way out of the zone. Guild shops are
scripts/data/guild_shops.lua, with each NPC's place and guild in the header of its script under scripts/zones.
"""
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from zones import parse_zone_ids, parse_zone_settings  # noqa: E402

# A run's name as players know the route, by Phoenix's run key. A run Phoenix adds or renames stops the refresh here.
TRAVEL_NAMES = {
    'selbina_mhaura_boat': ('Boats', 'Selbina to Mhaura'),
    'mhaura_selbina_boat': ('Boats', 'Mhaura to Selbina'),
    'mhaura_whitegate_boat': ('Boats', 'Mhaura to Whitegate'),
    'whitegate_mhaura_boat': ('Boats', 'Whitegate to Mhaura'),
    'whitegate_nashmau_boat': ('Boats', 'Whitegate to Nashmau'),
    'nashmau_whitegate_boat': ('Boats', 'Nashmau to Whitegate'),
    'jeuno_sandoria_airship': ('Airships', "Jeuno to San d'Oria"),
    'jeuno_bastok_airship': ('Airships', 'Jeuno to Bastok'),
    'jeuno_windurst_airship': ('Airships', 'Jeuno to Windurst'),
    'jeuno_kazham_airship': ('Airships', 'Jeuno to Kazham'),
    'sandoria_jeuno_airship': ('Airships', "San d'Oria to Jeuno"),
    'bastok_jeuno_airship': ('Airships', 'Bastok to Jeuno'),
    'windurst_jeuno_airship': ('Airships', 'Windurst to Jeuno'),
    'kazham_jeuno_airship': ('Airships', 'Kazham to Jeuno'),
    'manaclip_bibiki_tours': ('Manaclipper', 'Bibiki Bay tour'),
    'manaclip_bibiki_purgonorgo': ('Manaclipper', 'Bibiki Bay to Purgonorgo Isle'),
    'manaclip_purgonorgo_bibiki': ('Manaclipper', 'Purgonorgo Isle to Bibiki Bay'),
    'barge_south_central': ('Barge', 'South to Central Landing'),
    'barge_central_south_day': ('Barge', 'Central to South Landing'),
    'barge_central_south_night': ('Barge', 'Central to South Landing'),
    'barge_south_north': ('Barge', 'South to North Landing'),
    'barge_north_central': ('Barge', 'North to Central Landing'),
}
GROUPS = ['Airships', 'Boats', 'Manaclipper', 'Barge']
BOARDING, LEAVING = 'docked', 'departing'  # the door opens as the ship docks

# A shop's kind from its script's header, the first word found; the headers name guilds in several ways.
GUILD_WORDS = [('Goldsmithing', 'Goldsmithing'), ('Smithing', 'Smithing'), ('Woodworking', 'Woodworking'),
               ('Cloth', 'Clothcraft'), ('Leather', 'Leathercraft'), ('Bone', 'Bonecraft'), ('Alchem', 'Alchemy'),
               ('Cooking', 'Cooking'), ('Fishing', 'Fishing'), ('Tenshodo', 'Tenshodo'), ('Linkshell', 'Linkshell')]
# Guilds with no guild point turn-ins, after the craft guilds and in this order.
LAST_GUILDS = ['Tenshodo', 'Linkshell']
# Merchants with guild hours that are no guild, left out: the goblins who sell crystal chips.
NOT_GUILDS = ['acts like a guild merchant']
WEEKDAYS = ['FIRESDAY', 'EARTHSDAY', 'WATERSDAY', 'WINDSDAY', 'ICEDAY', 'LIGHTNINGDAY', 'LIGHTSDAY', 'DARKSDAY']
HEADER_LINES = 8
POINT_NUMBERS = 3   # x, y and z; a zoneline's arrival has your facing after them
BOX_NUMBERS = 6     # two corners, and a turn about its middle after them when it has one
NUMBER = r'-?\d+(?:\.\d+)?'


class WorldDataError(ValueError):
    pass


def parse_runs(text: str, zone: str) -> dict:
    """Each run of the zone's transport block: its door, boundary, cycle, offset and phases as (state, seconds or
    None)."""
    runs, run, in_block, in_phases = {}, None, False, False
    for line in text.splitlines():
        line = line.split('#', 1)[0].rstrip()
        if not line.strip():
            continue
        indent = len(line) - len(line.lstrip())
        if indent == 0:
            in_block = line == 'transport:'
            continue
        if not in_block:
            continue
        key, _, value = line.strip().partition(':')
        value = value.strip()
        if indent == 4:
            run = runs.setdefault(key, {'door': None, 'boundary': None, 'every': None, 'offset': 0, 'phases': []})
            in_phases = False
        elif run is None:
            continue
        elif indent == 6:
            in_phases = key == 'phases'
            if key in ('door', 'boundary'):
                run[key] = value
            elif key in ('every', 'offset'):
                if not value.isdigit():
                    raise WorldDataError(f'{zone}: {key} of a run is {value}, not a number')
                run[key] = int(value)
        elif in_phases and indent == 8 and key == '- state':
            run['phases'].append([value, None])
        elif in_phases and indent == 10 and key == 'seconds' and run['phases']:
            run['phases'][-1][1] = int(value)
    return runs


def times(key: str, run: dict) -> tuple:
    """Where in its cycle the run's door opens and where it leaves."""
    every, phases = run['every'], run['phases']
    if not every:
        raise WorldDataError(f'run {key} has no cycle')
    unset = [state for state, seconds in phases if seconds is None]
    if len(unset) > 1:
        raise WorldDataError(f'run {key} leaves the length of {", ".join(unset)} unset')
    rest = every - sum(seconds for _, seconds in phases if seconds is not None)
    starts, at = {}, 0
    for state, seconds in phases:
        starts.setdefault(state, at)
        at += rest if seconds is None else seconds
    for state in (BOARDING, LEAVING):
        if state not in starts:
            raise WorldDataError(f'run {key} has no {state} phase')
    return (run['offset'] + starts[BOARDING]) % every, (run['offset'] + starts[LEAVING]) % every


def point(text: str, where: str) -> tuple:
    """The x, y and z of a list in zone.yaml, as Phoenix writes them."""
    numbers = [number.strip() for number in text.strip('[]').split(',')]
    if len(numbers) < POINT_NUMBERS or not all(re.fullmatch(NUMBER, number) for number in numbers[:POINT_NUMBERS]):
        raise WorldDataError(f'{where} is {text}, not a place')
    return tuple(numbers[:POINT_NUMBERS])


def parse_zonelines(text: str, zone: str) -> dict:
    """Each way out of the zone by its key: where it is, the zone it leads to and where you arrive there. One may
    lead back into its own zone, as a Mog House door does."""
    lines, line, in_block = {}, None, False
    for row in text.splitlines():
        row = row.split('#', 1)[0].rstrip()
        if not row.strip():
            continue
        indent = len(row) - len(row.lstrip())
        if indent == 0:
            in_block = row == 'zonelines:'
            continue
        if not in_block:
            continue
        key, _, value = row.strip().partition(':')
        if indent == 2:
            line = lines.setdefault(key, {})
        elif indent == 4 and line is not None and key in ('from', 'to', 'at'):
            line[key] = value.strip()
    for key, line in lines.items():
        if missing := [part for part in ('from', 'to', 'at') if part not in line]:
            raise WorldDataError(f'{zone}: zoneline {key} has no {" or ".join(missing)}')
        for part in ('from', 'at'):
            line[part] = point(line[part], f'{zone}: {part} of zoneline {key}')
    return lines


def parse_boxes(text: str) -> dict:
    """Each box a zone's script registers, by its number: its two corners, and its turn when it has one."""
    boxes = {}
    for call in re.findall(r'^\s*\w+:registerCuboidTriggerArea\(([^)]*)\)', text, flags=re.M):
        number, *box = (field.strip() for field in call.split(','))
        if len(box) in (BOX_NUMBERS, BOX_NUMBERS + 1) and all(re.fullmatch(NUMBER, field) for field in box):
            boxes[number] = tuple(box)
    return boxes


def zone_ids(server: pathlib.Path) -> dict:
    return parse_zone_ids((server / 'data' / 'enums' / 'zone.yaml').read_text(encoding='utf-8'))


def build_travel(server: pathlib.Path, names: dict = TRAVEL_NAMES) -> list:
    """Each route: its group, name, cycle and departures, the zone it leaves from and the box you board it in."""
    ids = zone_ids(server)
    folders = parse_zone_settings((server / 'sql' / 'zone_settings.sql').read_text(encoding='utf-8'))
    found = {}
    for path in sorted((server / 'data' / 'zones').glob('*/zone.yaml')):
        zone, boxes = path.parent.name, None
        for key, run in parse_runs(path.read_text(encoding='utf-8'), zone).items():
            if run['door'] is None:
                continue
            if key in found:
                raise WorldDataError(f'run {key} is in two zones')
            if key not in names:
                raise WorldDataError(f'{zone} has run {key}, which has no name here')
            if zone not in ids or ids[zone] not in folders:
                raise WorldDataError(f'{zone}, where run {key} docks, is no zone Phoenix lists')
            if boxes is None:
                boxes = parse_boxes((server / 'scripts' / 'zones' / folders[ids[zone]] / 'Zone.lua').read_text(encoding='utf-8'))
            if run['boundary'] not in boxes:
                raise WorldDataError(f'run {key} boards in boundary {run["boundary"]}, which {zone} has no box for')
            run['zone'], run['box'] = ids[zone], boxes[run['boundary']]
            found[key] = run
    if missing := sorted(set(names) - set(found)):
        raise WorldDataError(f'no zone has the runs {", ".join(missing)}')
    routes = {}
    for key, run in found.items():
        group, name = names[key]
        route = routes.setdefault((group, name), [run['every'], [], run['zone'], run['box']])
        if route[0] != run['every']:
            raise WorldDataError(f'the runs of {name} have cycles of {route[0]} and {run["every"]} seconds')
        if route[2:] != [run['zone'], run['box']]:
            raise WorldDataError(f'the runs of {name} board in two places')
        route[1].append(times(key, run))
    return [(group, name, every, sorted(departures), zone, box)
            for (group, name), (every, departures, zone, box) in sorted(routes.items(), key=lambda r: (GROUPS.index(r[0][0]), r[0][1]))]


def build_zonelines(server: pathlib.Path) -> list:
    """Each way between zones: the zone it is in, where, the zone it leads to and where you arrive there."""
    ids = zone_ids(server)
    rows = []
    for path in sorted((server / 'data' / 'zones').glob('*/zone.yaml')):
        zone = path.parent.name
        for key, line in sorted(parse_zonelines(path.read_text(encoding='utf-8'), zone).items()):
            if zone not in ids or line['to'] not in ids:
                raise WorldDataError(f'{zone}: zoneline {key} leads to {line["to"]}, and one of the two is no zone Phoenix lists')
            rows.append((ids[zone], line['from'], ids[line['to']], line['at']))
    return sorted(rows, key=lambda row: row[0])


def guild_kind(header: str):
    return next((kind for word, kind in GUILD_WORDS if word.lower() in header.lower()), None)


def build_guilds(server: pathlib.Path) -> list:
    text = (server / 'scripts' / 'data' / 'guild_shops.lua').read_text(encoding='utf-8')
    parts = re.split(r"^    \['([^']+)'\] =", text, flags=re.M)
    entries = list(zip(parts[1::2], parts[2::2]))
    scripts = {}
    for path in sorted((server / 'scripts' / 'zones').glob('*/npcs/*.lua')):
        scripts.setdefault(path.stem, path)  # an NPC on a ship and its pirates' copy: the first
    shops, aliases = {}, {}
    for npc, body in entries:
        if shared := re.search(r"sharedStock\s*=\s*'([^']+)'", body):
            aliases.setdefault(shared.group(1), []).append(npc)
            continue
        hours = re.search(r'hours\s*=\s*\{\s*(\d+)\s*,\s*(\d+)\s*\}', body)
        holiday = re.search(r'holiday\s*=\s*xi\.day\.([A-Z]+)', body)
        if not hours or not holiday or holiday.group(1) not in WEEKDAYS:
            raise WorldDataError(f'guild_shops.lua gives {npc} no hours or holiday')
        if npc not in scripts:
            raise WorldDataError(f'guild_shops.lua has {npc}, who has no script')
        header = '\n'.join(scripts[npc].read_text(encoding='utf-8').splitlines()[:HEADER_LINES])
        if any(words.lower() in header.lower() for words in NOT_GUILDS):
            continue
        area, kind = re.search(r'--\s*Area:\s*(.+)', header), guild_kind(header)
        if not area or not kind:
            raise WorldDataError(f'the script of {npc} names no place or no guild HeadsUp knows')
        shops[npc] = (kind, area.group(1).strip(), int(hours.group(1)), int(hours.group(2)),
                      WEEKDAYS.index(holiday.group(1)))
    if strays := sorted(set(aliases) - set(shops)):
        raise WorldDataError(f'guild_shops.lua shares the stock of {", ".join(strays)}, which is no shop')
    rows = []
    for npc, (kind, zone, opens, closes, holiday) in shops.items():
        names = ', '.join(name.replace('_', ' ') for name in [npc] + aliases.get(npc, []))
        rows.append((kind, names, zone, opens, closes, holiday))
    last = {kind: place + 1 for place, kind in enumerate(LAST_GUILDS)}
    return sorted(rows, key=lambda row: (last.get(row[0], 0), row[0], row[2], row[1]))


# synth_recipes.sql's fields: its Result is the 22nd, its three high qualities the next three.
RECIPE_RESULT, RECIPE_HIGH = 21, (22, 23, 24)
# guild_item_points.sql's rows: guild, item, rank, points, the most a day, pattern.
TURN_IN_FIELDS = 6


def build_high_quality(server: pathlib.Path) -> list:
    """The guild point turn-ins that are another's high quality: of each rank's pair, the one a recipe makes when it
    makes the other at high quality. A pair no recipe links is an error, as the plugin would have to guess."""
    high_of = {}
    recipes = (server / 'sql' / 'synth_recipes.sql').read_text(encoding='utf-8', errors='replace')
    for values in re.findall(r'^INSERT INTO `synth_recipes` VALUES \((.*?)\);', recipes, flags=re.M):
        fields = [field.strip() for field in values.split(',')]
        if len(fields) <= max(RECIPE_HIGH) or not all(fields[i].isdigit() for i in (RECIPE_RESULT, *RECIPE_HIGH)):
            continue
        result = int(fields[RECIPE_RESULT])
        high_of.setdefault(result, set()).update(int(fields[i]) for i in RECIPE_HIGH if int(fields[i]) not in (0, result))
    turn_ins = (server / 'sql' / 'guild_item_points.sql').read_text(encoding='utf-8')
    ranks = {}
    for values in re.findall(r'\(([0-9, ]+)\)', turn_ins.split('INSERT INTO', 1)[-1]):
        fields = [int(field) for field in values.split(',')]
        if len(fields) == TURN_IN_FIELDS:
            guild, item, rank, _, _, pattern = fields
            ranks.setdefault((guild, pattern, rank), []).append(item)
    high = set()
    for (guild, pattern, rank), items in sorted(ranks.items()):
        if len(items) != 2:
            continue
        first, second = items
        if second in high_of.get(first, ()):
            high.add(second)
        elif first in high_of.get(second, ()):
            high.add(first)
        else:
            raise WorldDataError(f'guild {guild} rank {rank} of pattern {pattern} takes {first} and {second}, '
                                 'which no recipe makes one of at high quality')
    return sorted(high)


def write(out: pathlib.Path, routes, shops, high, lines) -> None:
    out.mkdir(parents=True, exist_ok=True)
    travel = ['group\tname\tevery\tdepartures\tzone\tbox'] + [
        f'{group}\t{name}\t{every}\t' + ','.join(f'{board}:{leave}' for board, leave in departures) + f'\t{zone}\t' + ','.join(box)
        for group, name, every, departures, zone, box in routes]
    (out / 'phoenix_travel.tsv').write_text('\n'.join(travel) + '\n', encoding='utf-8')
    ways = ['zone\tfrom\tto\tat'] + [f'{zone}\t{",".join(here)}\t{to}\t{",".join(there)}' for zone, here, to, there in lines]
    (out / 'phoenix_zonelines.tsv').write_text('\n'.join(ways) + '\n', encoding='utf-8')
    guilds = ['guild\tshops\tzone\topen\tclose\tholiday'] + ['\t'.join(str(field) for field in row) for row in shops]
    (out / 'phoenix_guilds.tsv').write_text('\n'.join(guilds) + '\n', encoding='utf-8')
    (out / 'phoenix_turnin_hq.tsv').write_text('\n'.join(['item'] + [str(item) for item in high]) + '\n', encoding='utf-8')


def main(argv) -> int:
    if len(argv) != 3:
        print('usage: world.py SERVER_DIR OUT_DIR', file=sys.stderr)
        return 2
    try:
        server = pathlib.Path(argv[1])
        routes, shops, high, lines = build_travel(server), build_guilds(server), build_high_quality(server), build_zonelines(server)
    except (OSError, WorldDataError) as error:
        print(f'world: {error}', file=sys.stderr)
        return 1
    write(pathlib.Path(argv[2]), routes, shops, high, lines)
    print(f'world: {len(routes)} routes, {len(lines)} zonelines, {len(shops)} guild shops and {len(high)} high quality turn-ins -> {argv[2]}')
    return 0


if __name__ == '__main__':
    raise SystemExit(main(sys.argv))
