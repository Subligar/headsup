#!/usr/bin/env python3
"""Read zone names, regions, weather pools and fishing messages from a Phoenix checkout into data/.

Usage: zones.py SERVER_DIR OUT_DIR. Phoenix keeps no display names, only script folder names, and no region column:
regions come from the switch in zoneutils.cpp's GetCurrentRegion, matched to zone numbers through data/enums/zone.yaml.
A zone's data/zones/<name>/zone.yaml names its weather pool, and data/weather.yaml holds the pools: phoenix_weather.tsv
has a row for each weather of each pool, the weathers by data/enums/weather.yaml's numbers. A zone's fishing messages
start at its FISHING_MESSAGE_OFFSET in scripts/zones/<folder>/IDs.lua, blank where it has none. A zone is a city (1)
when its zone.yaml has city among its types, as the server's fishing skill-up reads it.
"""
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from gen_zones import DAYS_PER_YEAR, POOLS_HEADER, UNKNOWN_REGION, ZONES_HEADER  # noqa: E402

# Script folders that lost an apostrophe, a hash or a spaced dash, and the ships with pirates aboard, which the client
# names as it does the same ships without (220, 221); the rest only trade underscores for spaces, and "dOria" and
# "dOraguille" take their apostrophe back by rule.
DISPLAY_NAMES = {
    'Carpenters_Landing': "Carpenters' Landing", 'PsoXja': "Pso'Xja", 'Mine_Shaft_2716': 'Mine Shaft #2716',
    'Riverne-Site_A01': 'Riverne - Site #A01', 'Riverne-Site_B01': 'Riverne - Site #B01',
    'Sealions_Den': "Sealion's Den", 'AlTaieu': "Al'Taieu", 'Grand_Palace_of_HuXzoi': "Grand Palace of Hu'Xzoi",
    'The_Garden_of_RuHmet': "The Garden of Ru'Hmet", 'The_Sanctuary_of_ZiTah': "The Sanctuary of Zi'Tah",
    'RoMaeve': "Ro'Maeve", 'Behemoths_Dominion': "Behemoth's Dominion", 'Ghoyus_Reverie': "Ghoyu's Reverie",
    'RuAun_Gardens': "Ru'Aun Gardens", 'Dragons_Aery': "Dragon's Aery",
    'Lower_Delkfutts_Tower': "Lower Delkfutt's Tower", 'Middle_Delkfutts_Tower': "Middle Delkfutt's Tower",
    'Upper_Delkfutts_Tower': "Upper Delkfutt's Tower", 'Crawlers_Nest': "Crawlers' Nest",
    'Crawlers_Nest_[S]': "Crawlers' Nest [S]", 'VeLugannon_Palace': "Ve'Lugannon Palace",
    'The_Shrine_of_RuAvitau': "The Shrine of Ru'Avitau", 'LaLoff_Amphitheater': "La'Loff Amphitheater",
    'King_Ranperres_Tomb': "King Ranperre's Tomb", 'Ordelles_Caves': "Ordelle's Caves", 'FeiYin': "Fei'Yin",
    'Ifrits_Cauldron': "Ifrit's Cauldron", 'QuBia_Arena': "Qu'Bia Arena", 'RuLude_Gardens': "Ru'Lude Gardens",
    'Outer_RaKaznar': "Outer Ra'Kaznar", 'Outer_RaKaznar_[U1]': "Outer Ra'Kaznar [U1]",
    'Outer_RaKaznar_[U2]': "Outer Ra'Kaznar [U2]", 'Outer_RaKaznar_[U3]': "Outer Ra'Kaznar [U3]",
    'RaKaznar_Inner_Court': "Ra'Kaznar Inner Court", 'RaKaznar_Turris': "Ra'Kaznar Turris",
    'Escha_ZiTah': "Escha - Zi'Tah", 'Escha_RuAun': "Escha - Ru'Aun", 'Balgas_Dais': "Balga's Dais",
    'Ship_bound_for_Selbina_Pirates': 'Ship bound for Selbina',
    'Ship_bound_for_Mhaura_Pirates': 'Ship bound for Mhaura',
}
SPACED_DASH_PREFIXES = ('Abyssea-', 'Promyvion-', 'Dynamis-')


class ZoneDataError(ValueError):
    pass


def display_name(script: str) -> str:
    if script in DISPLAY_NAMES:
        return DISPLAY_NAMES[script]
    name = script
    for prefix in SPACED_DASH_PREFIXES:
        if name.startswith(prefix):
            name = prefix[:-1] + ' - ' + name[len(prefix):]
    return re.sub(r"\bd(O[a-z])", r"d'\1", name.replace('_', ' '))


def parse_zone_settings(text: str) -> dict:
    rows = re.findall(r"\((\d+),'[^']*',\d+,'([^']*)'", text)
    if not rows:
        raise ZoneDataError('zone_settings.sql lists no zones')
    return {int(zone): name for zone, name in rows}


def parse_zone_ids(text: str) -> dict:
    return {name: int(value) for name, value in re.findall(r'^  ([a-z0-9_]+):\s+(\d+)', text, re.M)}


def pascal(snake: str) -> str:
    return ''.join(part.capitalize() for part in snake.split('_'))


def parse_regions(text: str, zone_ids: dict, region_ids: dict) -> dict:
    definition = re.search(r'^auto GetCurrentRegion\(', text, re.M)
    if definition is None:
        raise ZoneDataError('zoneutils.cpp has no GetCurrentRegion')
    start = definition.start()
    end = text.find('\n}\n', start)
    if end < 0:
        raise ZoneDataError('zoneutils.cpp: GetCurrentRegion has no end')
    body = text[start:end]
    by_pascal = {pascal(name): zone for name, zone in zone_ids.items()}
    regions, pending = {}, []
    for case, region in re.findall(r'case xi::ZoneId::(\w+):|return xi::Region::(\w+);', body):
        if case:
            if case not in by_pascal:
                raise ZoneDataError(f'zoneutils.cpp names zone {case}, which zone.yaml does not list')
            pending.append(by_pascal[case])
            continue
        if region not in region_ids:
            raise ZoneDataError(f'zoneutils.cpp names region {region}, which region.yaml does not list')
        for zone in pending:
            regions[zone] = region_ids[region]
        pending = []
    return regions


def parse_pools(text: str, weather_ids: dict) -> dict:
    """Each pool by name: its first roll, its first weather, and each of its weathers' duration, the weathers it can
    follow and its weights, a row for each day it gives."""
    def weather(name: str) -> int:
        if name not in weather_ids:
            raise ZoneDataError(f'weather.yaml names weather {name}, which weather.yaml\'s enum does not list')
        return weather_ids[name]

    def numbers(value: str) -> list:
        return [int(n) for n in re.findall(r'\d+', value)]

    pools, pool, kind, inside = {}, None, None, False
    for line in text.splitlines():
        line = line.split('#', 1)[0].rstrip()
        if not line:
            continue
        indent = len(line) - len(line.lstrip())
        key, _, value = line.strip().partition(':')
        value = value.strip()
        if indent == 0:
            inside = key == 'weather'
        elif not inside:
            continue
        elif indent == 2:
            pool = pools[key] = {'weathers': {}}
        elif indent == 4 and key == 'rolls':
            pool['first'] = numbers(value)[0]
        elif indent == 4 and key == 'initial_weather':
            pool['initial'] = weather(value)
        elif indent == 6:
            kind = pool['weathers'][weather(key)] = {'after': [], 'weights': {}}
        elif indent == 8 and key == 'duration':
            kind['duration'] = numbers(value)
        elif indent == 8 and key == 'after':
            kind['after'] = sorted(weather(name.strip()) for name in value.strip('[]').split(','))
        elif indent == 10:
            kind['weights'][int(key)] = numbers(value)
    if not pools:
        raise ZoneDataError('weather.yaml lists no weather pools')
    for name, pool in pools.items():
        if 'first' not in pool or 'initial' not in pool or not pool['weathers']:
            raise ZoneDataError(f'weather.yaml gives pool {name} no rolls, first weather or weathers')
        for kind in pool['weathers'].values():
            days = sorted(kind['weights'])
            if ('duration' not in kind or len(kind['duration']) != 2 or not days
                    or days != [day * (DAYS_PER_YEAR // len(days)) for day in range(len(days))]):
                raise ZoneDataError(f'weather.yaml gives pool {name} a weather without its duration, or weights on '
                                    'days not evenly spread over the year')
    return pools


def parse_pool(text: str) -> str:
    found = re.search(r'^weather:\s*(\w+)', text, re.MULTILINE)
    return found.group(1) if found else ''


def parse_fishing(text: str):
    found = re.search(r'\bFISHING_MESSAGE_OFFSET\s*=\s*(\d+)', text)
    return int(found.group(1)) if found else ''


def parse_city(text: str) -> int:
    found = re.search(r'^type:\s*\[([^\]]*)\]', text, re.MULTILINE)
    return int(found is not None and 'city' in (kind.strip() for kind in found.group(1).split(',')))


def build(server: pathlib.Path):
    def read(relative: str) -> str:
        return (server / relative).read_text(encoding='utf-8')

    names = parse_zone_settings(read('sql/zone_settings.sql'))
    zone_ids = parse_zone_ids(read('data/enums/zone.yaml'))
    folders = {zone: name for name, zone in zone_ids.items()}
    regions = parse_regions(read('src/map/utils/zoneutils.cpp'), zone_ids,
                            {pascal(name): value for name, value in parse_zone_ids(read('data/enums/region.yaml')).items()})
    pools = parse_pools(read('data/weather.yaml'), parse_zone_ids(read('data/enums/weather.yaml')))
    rows = []
    for zone in sorted(names):
        ids = server / 'scripts' / 'zones' / names[zone] / 'IDs.lua'
        fishing = parse_fishing(ids.read_text(encoding='utf-8')) if ids.is_file() else ''
        kind = server / 'data' / 'zones' / folders.get(zone, '') / 'zone.yaml'
        settings = kind.read_text(encoding='utf-8') if zone in folders and kind.is_file() else ''
        pool = parse_pool(settings)
        if pool and pool not in pools:
            raise ZoneDataError(f'zone {zone} names weather pool {pool}, which weather.yaml does not have')
        rows.append((zone, display_name(names[zone]), regions.get(zone, UNKNOWN_REGION), pool, fishing,
                     parse_city(settings)))
    return rows, pools


def write(out: pathlib.Path, rows, pools) -> None:
    out.mkdir(parents=True, exist_ok=True)
    zones = [ZONES_HEADER] + ['\t'.join(map(str, row)) for row in rows]
    (out / 'phoenix_zones.tsv').write_text('\n'.join(zones) + '\n', encoding='utf-8')
    weather = [POOLS_HEADER]
    for name in sorted(pools):
        pool = pools[name]
        for kind in sorted(pool['weathers']):
            spec = pool['weathers'][kind]
            weights = '/'.join(','.join(map(str, spec['weights'][day])) for day in sorted(spec['weights']))
            weather.append('\t'.join(map(str, [name, pool['first'], pool['initial'], kind, *spec['duration'],
                                                 ','.join(map(str, spec['after'])), weights])))
    (out / 'phoenix_weather.tsv').write_text('\n'.join(weather) + '\n', encoding='utf-8')


def main(argv) -> int:
    if len(argv) != 3:
        print('usage: zones.py SERVER_DIR OUT_DIR', file=sys.stderr)
        return 2
    try:
        rows, pools = build(pathlib.Path(argv[1]))
    except (OSError, ZoneDataError) as error:
        print(f'zones: {error}', file=sys.stderr)
        return 1
    write(pathlib.Path(argv[2]), rows, pools)
    print(f'zones: {len(rows)} zones, {len(pools)} weather pools -> {argv[2]}')
    return 0


if __name__ == '__main__':
    raise SystemExit(main(sys.argv))
