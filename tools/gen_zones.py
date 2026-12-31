#!/usr/bin/env python3
"""Generate src/generated/zones.inc from data/phoenix_zones.tsv and src/generated/weather.inc from
data/phoenix_weather.tsv.

With --check DIR, check DIR's two files by the same rules and write nothing: refresh.sh does, before it copies a
Phoenix refresh's zone files into data/.
"""
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from gen_mobdata import c_string  # noqa: E402

LAST_REGION = 45
UNKNOWN_REGION = 255
NO_POOL = 255
NO_FISHING = 0  # zones.h's kNoFishing
WEATHER_COUNT = 20  # weather.h's kWeatherCount
DAYS_PER_YEAR = 360
MINUTES_PER_DAY = 1440
MOST_WEIGHT = 255
MOST_LENGTH = 0xFFFF
ANY_BEFORE = 0xFFFFFFFF  # a weather that can follow any
ZONES_HEADER = 'id\tname\tregion\tweather\tfishing\tcity'
POOLS_HEADER = 'pool\tfirst_roll\tinitial\tweather\tduration\tspan\tafter\tweights'


class DataError(ValueError):
    pass


def parse_zones(text: str) -> list:
    lines = text.splitlines()
    if not lines or lines[0] != ZONES_HEADER:
        raise DataError('phoenix_zones.tsv: the header must be ' + ZONES_HEADER.replace('\t', ', '))
    zones, seen = [], set()
    for number, line in enumerate(lines[1:], start=2):
        fields = line.split('\t')
        if (len(fields) != 6 or not fields[0].isdigit() or not fields[2].isdigit()
                or not (fields[4] == '' or fields[4].isdigit()) or fields[5] not in ('0', '1')):
            raise DataError(f'phoenix_zones.tsv line {number}: id, name, region, weather pool, fishing and city, '
                            'the numbers whole and city 0 or 1')
        zone, region = int(fields[0]), int(fields[2])
        if zone in seen:
            raise DataError(f'phoenix_zones.tsv line {number}: zone {zone} again')
        if region > LAST_REGION and region != UNKNOWN_REGION:
            raise DataError(f'phoenix_zones.tsv line {number}: region {region} is not one of Phoenix\'s')
        seen.add(zone)
        zones.append({'id': zone, 'name': fields[1], 'region': region, 'pool': fields[3],
                      'fishing': int(fields[4]) if fields[4] else NO_FISHING, 'city': fields[5] == '1'})
    return sorted(zones, key=lambda z: z['id'])


def parse_pools(text: str) -> list:
    """The pools in the file's order, each with its weathers in theirs."""
    lines = text.splitlines()
    if not lines or lines[0] != POOLS_HEADER:
        raise DataError('phoenix_weather.tsv: the header must be ' + POOLS_HEADER.replace('\t', ', '))
    pools = []
    for number, line in enumerate(lines[1:], start=2):
        where = f'phoenix_weather.tsv line {number}'
        fields = line.split('\t')
        if len(fields) != 8 or not all(field.isdigit() for field in fields[1:6]):
            raise DataError(f'{where}: pool, first roll, first weather, weather, duration, span, after and weights')
        try:
            after = [int(kind) for kind in fields[6].split(',')] if fields[6] else []
            rows = [[int(value) for value in row.split(',')] for row in fields[7].split('/')]
        except ValueError:
            raise DataError(f'{where}: after and weights must be numbers') from None
        name, first, initial, kind, duration, span = fields[0], *map(int, fields[1:6])
        if not pools or pools[-1]['name'] != name:
            if any(pool['name'] == name for pool in pools):
                raise DataError(f'{where}: pool {name} again, apart from its other rows')
            pools.append({'name': name, 'first': first, 'initial': initial, 'days': len(rows),
                          'times': len(rows[0]), 'weathers': []})
        pool = pools[-1]
        if (first, initial) != (pool['first'], pool['initial']):
            raise DataError(f'{where}: pool {name} starts with another roll or weather than on its first row')
        if any(w >= WEATHER_COUNT for w in [initial, kind, *after]):
            raise DataError(f'{where}: weather past the last, {WEATHER_COUNT - 1}')
        if pool['weathers'] and kind <= pool['weathers'][-1]['weather']:
            raise DataError(f'{where}: pool {name}\'s weathers must come in order, each once')
        if not 0 < duration <= MOST_LENGTH or not 0 < span <= MOST_LENGTH:
            raise DataError(f'{where}: a duration and span from 1 to {MOST_LENGTH}')
        if (len(rows) != pool['days'] or any(len(row) != pool['times'] for row in rows)
                or DAYS_PER_YEAR % pool['days'] or MINUTES_PER_DAY % pool['times']):
            raise DataError(f'{where}: pool {name}\'s weights need {pool["days"]} rows of {pool["times"]}, '
                            'which divide the year and the day evenly')
        if any(value > MOST_WEIGHT for row in rows for value in row):
            raise DataError(f'{where}: weights from 0 to {MOST_WEIGHT}')
        pool['weathers'].append({'weather': kind, 'duration': duration, 'span': span, 'after': after,
                                 'weights': [value for row in rows for value in row]})
    for pool in pools:
        if pool['initial'] not in [w['weather'] for w in pool['weathers']]:
            raise DataError(f'pool {pool["name"]} starts with a weather it does not have')
    return pools


def generate(zones: list, pools: list) -> str:
    if len(pools) >= NO_POOL:
        raise DataError(f'{len(pools)} weather pools do not fit a byte')
    index = {pool['name']: number for number, pool in enumerate(pools)}
    for number, zone in enumerate(zones):
        if zone['id'] != number:
            raise DataError(f'zone {number} is missing: the plugin finds a zone at its id in the table')
        if zone['pool'] and zone['pool'] not in index:
            raise DataError(f'zone {zone["id"]} names weather pool {zone["pool"]}, which phoenix_weather.tsv lacks')
    lines = ['// Generated by tools/gen_zones.py from data/phoenix_zones.tsv.', '// Do not edit.',
             f'static_assert(kUnknownRegion == {UNKNOWN_REGION}, "gen_zones.py writes {UNKNOWN_REGION} for none");',
             f'static_assert(kNoWeatherPool == {NO_POOL}, "gen_zones.py writes {NO_POOL} for none");',
             f'static_assert(kNoFishing == {NO_FISHING}, "gen_zones.py writes {NO_FISHING} for none");',
             f'constexpr size_t kRegionCount = {LAST_REGION + 1};', 'const ZoneRecord kZones[] = {']
    lines += [f'    {{{c_string(z["name"])}, {z["region"]}, {index.get(z["pool"], NO_POOL)}, {z["fishing"]}, '
              f'{str(z["city"]).lower()}}},' for z in zones]
    lines.append('};')
    return '\n'.join(lines) + '\n'


def generate_pools(pools: list) -> str:
    lines = ['// Generated by tools/gen_zones.py from data/phoenix_weather.tsv.', '// Do not edit.',
             f'static_assert(kWeatherCount == {WEATHER_COUNT}, "gen_zones.py checks weathers against {WEATHER_COUNT}");']
    for p, pool in enumerate(pools):
        for w, kind in enumerate(pool['weathers']):
            lines.append(f'const uint8_t kWeights{p}_{w}[] = {{' + ', '.join(map(str, kind['weights'])) + '};')
        lines.append(f'const PooledWeather kPooled{p}[] = {{')
        for w, kind in enumerate(pool['weathers']):
            after = sum(1 << before for before in kind['after']) if kind['after'] else ANY_BEFORE
            lines.append(f'    {{Weather{{{kind["weather"]}}}, {kind["duration"]}, {kind["span"]}, 0x{after:08x}u, '
                         f'kWeights{p}_{w}}},')
        lines.append('};')
    lines.append('const WeatherPool kWeatherPools[] = {')
    lines += [f'    {{{c_string(pool["name"])}, {pool["first"]}, Weather{{{pool["initial"]}}}, {pool["days"]}, '
              f'{pool["times"]}, kPooled{p}}},' for p, pool in enumerate(pools)]
    lines.append('};')
    return '\n'.join(lines) + '\n'


def main(argv) -> int:
    root = pathlib.Path(__file__).resolve().parent.parent
    check = argv[1:2] == ['--check']
    if len(argv) != (3 if check else 1):
        print('usage: gen_zones.py [--check DATA_DIR]', file=sys.stderr)
        return 2
    data = pathlib.Path(argv[2]) if check else root / 'data'
    try:
        zones = parse_zones((data / 'phoenix_zones.tsv').read_text(encoding='utf-8'))
        pools = parse_pools((data / 'phoenix_weather.tsv').read_text(encoding='utf-8'))
        texts = {'zones.inc': generate(zones, pools), 'weather.inc': generate_pools(pools)}
    except (OSError, DataError) as error:
        print(f'gen_zones: {error}', file=sys.stderr)
        return 1
    if check:
        print(f'zones: {len(zones)} zones, {len(pools)} weather pools in {data} pass')
        return 0
    out = root / 'src' / 'generated'
    out.mkdir(parents=True, exist_ok=True)
    for name, text in texts.items():
        (out / name).write_text(text, encoding='utf-8')
    print(f'zones: {len(zones)} zones, {len(pools)} weather pools -> {out}')
    return 0


if __name__ == '__main__':
    raise SystemExit(main(sys.argv))
