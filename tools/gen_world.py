#!/usr/bin/env python3
"""Generate src/generated/world.inc from data/phoenix_travel.tsv, data/phoenix_zonelines.tsv, data/phoenix_guilds.tsv
and data/phoenix_turnin_hq.tsv, with each route's and guild shop's region from data/phoenix_zones.tsv.

With --check DIR, check DIR's five files by the same rules and write nothing: refresh.sh does, before it copies a
Phoenix refresh's files into data/.
"""
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from gen_mobdata import c_string  # noqa: E402
from gen_zones import UNKNOWN_REGION, parse_zones  # noqa: E402

TRAVEL_HEADER = 'group\tname\tevery\tdepartures\tzone\tbox'
ZONELINES_HEADER = 'zone\tfrom\tto\tat'
GUILDS_HEADER = 'guild\tshops\tzone\topen\tclose\tholiday'
HIGH_HEADER = 'item'
MOST_ITEM = 0xFFFF
MOST_DEPARTURES = 2  # a route's runs, as the plugin's table holds them
MOST_SECONDS = 0xFFFF
POINT_NUMBERS = 3
BOX_NUMBERS = 2 * POINT_NUMBERS  # a low and a high corner; a turned box has its turn after them
NO_TURN = 0.0
HOURS_A_DAY, DAYS_A_WEEK = 24, 8
# A route's group, as Phoenix's zone data names it, and how a player takes it.
MODES = {'Airships': 'Airship', 'Boats': 'Boat', 'Manaclipper': 'Manaclipper', 'Barge': 'Barge'}
TOUR = ' tour'  # a route that comes back where it left, "Bibiki Bay tour"


class DataError(ValueError):
    pass


def rows(text: str, header: str, name: str):
    lines = text.splitlines()
    if not lines or lines[0] != header:
        raise DataError(f'{name}: the header must be ' + header.replace('\t', ', '))
    for number, line in enumerate(lines[1:], start=2):
        yield number, line.split('\t')


def numbers(text: str, counts: tuple, where: str) -> list:
    try:
        found = [float(number) for number in text.split(',')]
    except ValueError:
        found = []
    if len(found) not in counts:
        raise DataError(f'{where}: {text} is not {" or ".join(str(count) for count in counts)} numbers')
    return found


def parse_travel(text: str) -> list:
    routes = []
    for number, fields in rows(text, TRAVEL_HEADER, 'phoenix_travel.tsv'):
        where = f'phoenix_travel.tsv line {number}'
        if len(fields) != 6 or not fields[0] or not fields[1] or not fields[2].isdigit() or not fields[4].isdigit():
            raise DataError(f'{where}: a group, a name, a cycle, departures, a zone and a box')
        box = numbers(fields[5], (BOX_NUMBERS, BOX_NUMBERS + 1), where)
        if any(low > high for low, high in zip(box[:POINT_NUMBERS], box[POINT_NUMBERS:BOX_NUMBERS])):
            raise DataError(f'{where}: the box {fields[5]} has a low corner past its high one')
        every = int(fields[2])
        departures = []
        for pair in fields[3].split(','):
            board, _, leave = pair.partition(':')
            if not board.isdigit() or not leave.isdigit() or int(board) >= every or int(leave) >= every:
                raise DataError(f'{where}: departure {pair} is not two times inside the {every} s cycle')
            departures.append((int(board), int(leave)))
        if not 0 < every <= MOST_SECONDS or not 0 < len(departures) <= MOST_DEPARTURES:
            raise DataError(f'{where}: the plugin holds cycles to {MOST_SECONDS} s and {MOST_DEPARTURES} departures')
        routes.append((fields[0], fields[1], every, departures, int(fields[4]), (box + [NO_TURN])[:BOX_NUMBERS + 1]))
    return routes


def parse_zonelines(text: str) -> list:
    """Each way between zones: its zone, where it is, the zone it leads to and where you arrive there."""
    lines = []
    for number, fields in rows(text, ZONELINES_HEADER, 'phoenix_zonelines.tsv'):
        where = f'phoenix_zonelines.tsv line {number}'
        if len(fields) != 4 or not fields[0].isdigit() or not fields[2].isdigit():
            raise DataError(f'{where}: a zone, a place, the zone it leads to and a place there')
        lines.append((int(fields[0]), numbers(fields[1], (POINT_NUMBERS,), where), int(fields[2]),
                      numbers(fields[3], (POINT_NUMBERS,), where)))
    return lines


def parse_guilds(text: str) -> list:
    shops = []
    for number, fields in rows(text, GUILDS_HEADER, 'phoenix_guilds.tsv'):
        where = f'phoenix_guilds.tsv line {number}'
        if len(fields) != 6 or not all(fields[:3]) or not all(field.isdigit() for field in fields[3:]):
            raise DataError(f'{where}: a guild, its shops, a zone, hours and a holiday')
        opens, closes, holiday = (int(field) for field in fields[3:])
        if not opens < closes <= HOURS_A_DAY or holiday >= DAYS_A_WEEK:
            raise DataError(f'{where}: open {opens} to {closes} on all but day {holiday} is no week of hours')
        shops.append((fields[0], fields[1], fields[2], opens, closes, holiday))
    return shops


def parse_high_quality(text: str) -> list:
    items = []
    for number, fields in rows(text, HIGH_HEADER, 'phoenix_turnin_hq.tsv'):
        if len(fields) != 1 or not fields[0].isdigit() or not 0 < int(fields[0]) <= MOST_ITEM:
            raise DataError(f'phoenix_turnin_hq.tsv line {number}: an item id')
        items.append(int(fields[0]))
    return items


def zone_regions(zones: list) -> dict:
    """Each zone's name and its region; a name two zones share must have one region."""
    regions = {}
    for zone in zones:
        if regions.setdefault(zone['name'], zone['region']) != zone['region']:
            raise DataError(f'phoenix_zones.tsv: {zone["name"]} is in two regions')
    return regions


def leg(group: str, name: str, zone: int, regions: dict) -> tuple:
    """How the route is taken and where to ("Airship to Bastok"), and the region it leaves from: its zone's."""
    if group not in MODES:
        raise DataError(f'phoenix_travel.tsv: {group} ({name}) is no group gen_world.py knows')
    where = 'tour' if name.endswith(TOUR) else 'to ' + name.split(' to ', 1)[-1]
    if regions.get(zone, UNKNOWN_REGION) == UNKNOWN_REGION:
        raise DataError(f'phoenix_travel.tsv: {name} leaves from zone {zone}, which phoenix_zones.tsv has in no region')
    return f'{MODES[group]} {where}', regions[zone]


def c_floats(values: list) -> str:
    return '{' + ', '.join(f'{value!r}f' for value in values) + '}'


def generate(routes: list, shops: list, high: list, ways: list, zones: list) -> str:
    regions, by_id = zone_regions(zones), {zone['id']: zone['region'] for zone in zones}
    lines = ['// Generated by tools/gen_world.py from data/phoenix_travel.tsv, data/phoenix_zonelines.tsv, data/phoenix_guilds.tsv, '
             'data/phoenix_turnin_hq.tsv and data/phoenix_zones.tsv. Do not edit.',
             f'static_assert(kMostDepartures == {MOST_DEPARTURES}, "gen_world.py writes {MOST_DEPARTURES} a route");',
             'const TravelRoute kTravelRoutes[] = {']
    legs = [leg(group, name, zone, by_id) for group, name, _, _, zone, _ in routes]
    for (group, name, every, departures, zone, box), (taken, region) in zip(routes, legs):
        times = ', '.join(f'{{{board}, {leave}}}' for board, leave in departures)
        # Two from one region to one place would read alike in its list ("Barge to Central Landing" from two landings).
        if legs.count((taken, region)) > 1:
            taken = f'{MODES[group]}: {name}'
        lines.append(f'    {{{c_string(group)}, {c_string(name)}, {every}, {len(departures)}, {{{times}}}, '
                     f'{c_string(taken)}, {region}, {zone}, {{{c_floats(box[:POINT_NUMBERS])}, '
                     f'{c_floats(box[POINT_NUMBERS:BOX_NUMBERS])}, {box[BOX_NUMBERS]!r}f}}}},')
    lines += ['};', 'const ZoneLine kZoneLines[] = {']
    for zone, here, to, there in sorted(ways, key=lambda way: way[0]):
        if zone not in by_id or to not in by_id:
            raise DataError(f'phoenix_zonelines.tsv: a way from zone {zone} to {to}, one of which phoenix_zones.tsv lacks')
        lines.append(f'    {{{zone}, {c_floats(here)}, {to}, {c_floats(there)}}},')
    lines += ['};', 'const GuildShop kGuildShops[] = {']
    for guild, names, zone, opens, closes, holiday in shops:
        if zone not in regions:
            raise DataError(f'phoenix_guilds.tsv: {guild} ({names}) is in {zone}, which phoenix_zones.tsv lacks')
        lines.append(f'    {{{c_string(guild)}, {c_string(names)}, {c_string(zone)}, {opens}, {closes}, {holiday}, '
                     f'{regions[zone]}}},')
    lines.append('};')
    lines.append('const uint16_t kHighQualityTurnIns[] = {' + ', '.join(str(item) for item in sorted(high)) + '};')
    return '\n'.join(lines) + '\n'


def main(argv) -> int:
    root = pathlib.Path(__file__).resolve().parent.parent
    check = argv[1:2] == ['--check']
    if len(argv) != (3 if check else 1):
        print('usage: gen_world.py [--check DATA_DIR]', file=sys.stderr)
        return 2
    data = pathlib.Path(argv[2]) if check else root / 'data'
    try:
        routes = parse_travel((data / 'phoenix_travel.tsv').read_text(encoding='utf-8'))
        shops = parse_guilds((data / 'phoenix_guilds.tsv').read_text(encoding='utf-8'))
        high = parse_high_quality((data / 'phoenix_turnin_hq.tsv').read_text(encoding='utf-8'))
        ways = parse_zonelines((data / 'phoenix_zonelines.tsv').read_text(encoding='utf-8'))
        zones = parse_zones((data / 'phoenix_zones.tsv').read_text(encoding='utf-8'))
        text = generate(routes, shops, high, ways, zones)
    except (OSError, DataError, ValueError) as error:
        print(f'gen_world: {error}', file=sys.stderr)
        return 1
    if check:
        print(f'world: {len(routes)} routes, {len(shops)} guild shops in {data} pass')
        return 0
    out = root / 'src' / 'generated' / 'world.inc'
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(text, encoding='utf-8')
    print(f'world: {len(routes)} routes, {len(shops)} guild shops -> {out}')
    return 0


if __name__ == '__main__':
    raise SystemExit(main(sys.argv))
