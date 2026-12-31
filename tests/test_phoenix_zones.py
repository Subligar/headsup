import pathlib
import tempfile
import unittest

from tooling import load

zones = load('tools/phoenix/zones.py')

DAYS = '2104' * 2160
SETTINGS = ("INSERT INTO `zone_settings` VALUES (100,'127.0.0.1',54230,'West_Ronfaure');\n"
            "INSERT INTO `zone_settings` VALUES (190,'127.0.0.1',54230,'King_Ranperres_Tomb');\n")
ZONE_YAML = 'values:\n  west_ronfaure:                  100\n  king_ranperres_tomb:            190\n'
REGION_YAML = ('meta:\n  cpp:\n    underlying: uint8_t\n\nvalues:\n  ronfaure:                0\n'
               '  zulkheim:                1\n  qufim_island:           10\n  unknown:               255\n')
ZONEUTILS = ('auto GetCurrentRegion(const xi::ZoneId zoneId) -> xi::Region\n{\n    switch (zoneId)\n    {\n'
             '        case xi::ZoneId::KingRanperresTomb:\n            return xi::Region::Ronfaure;\n'
             '        case xi::ZoneId::WestRonfaure:\n            return xi::Region::QufimIsland;\n'
             '        default:\n            return xi::Region::Unknown;\n'
             '    }\n}\n')
KEPT_ZONES = 'id\tname\tregion\tcalendar\tfishing\tcity\n100\tWest Ronfaure\t10\t0\t7052\t0\n190\tx\t0\t0\t\t1\n'
KEPT_WEATHER = 'calendar\tdays\n0\t' + DAYS + '\n'
WEST_RONFAURE_IDS = ('zones[xi.zone.WEST_RONFAURE] =\n{\n    text =\n    {\n'
                     '        FISHING_MESSAGE_OFFSET        = 7052, -- You can\'t fish here.\n    },\n}\n')
CITY_YAML = '# yaml-language-server: $schema=../../schemas/zone.schema.json\n\ntype: [city]\nmisc: [mog]\n'
OUTDOORS_YAML = 'type: [outdoors]\nmisc: [mazurka]\n'
REAL = pathlib.Path.home() / '.cache' / 'headsup-phoenix' / 'server'


def checkout(root: pathlib.Path, weather: str = KEPT_WEATHER, zoneutils: str = ZONEUTILS) -> pathlib.Path:
    for relative, text in [('sql/zone_settings.sql', SETTINGS), ('kept/phoenix_zones.tsv', KEPT_ZONES),
                           ('kept/phoenix_weather.tsv', weather),
                           ('data/enums/zone.yaml', ZONE_YAML), ('data/enums/region.yaml', REGION_YAML),
                           ('src/map/utils/zoneutils.cpp', zoneutils),
                           ('scripts/zones/West_Ronfaure/IDs.lua', WEST_RONFAURE_IDS),
                           ('data/zones/west_ronfaure/zone.yaml', OUTDOORS_YAML),
                           ('data/zones/king_ranperres_tomb/zone.yaml', CITY_YAML)]:
        path = root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding='utf-8')
    return root


class DisplayNames(unittest.TestCase):
    def test_script_folders_become_the_names_players_know(self):
        for script, shown in [('Valkurm_Dunes', 'Valkurm Dunes'), ('King_Ranperres_Tomb', "King Ranperre's Tomb"),
                              ('Southern_San_dOria_[S]', "Southern San d'Oria [S]"),
                              ('Chateau_dOraguille', "Chateau d'Oraguille"),
                              ('Dynamis-San_dOria', "Dynamis - San d'Oria"),
                              ('Abyssea-La_Theine', 'Abyssea - La Theine'),
                              ('Riverne-Site_A01', 'Riverne - Site #A01'), ('RuLude_Gardens', "Ru'Lude Gardens"),
                              ('Mine_Shaft_2716', 'Mine Shaft #2716'),
                              ('Bastok-Jeuno_Airship', 'Bastok-Jeuno Airship'), ('Balgas_Dais', "Balga's Dais"),
                              ('Ship_bound_for_Selbina_Pirates', 'Ship bound for Selbina'),
                              ('Ship_bound_for_Mhaura_Pirates', 'Ship bound for Mhaura')]:
            self.assertEqual(zones.display_name(script), shown)


def build(root: pathlib.Path):
    return zones.build(root, root / 'kept')


class Build(unittest.TestCase):
    def test_zones_get_names_regions_and_shared_calendars(self):
        with tempfile.TemporaryDirectory() as tmp:
            rows, calendars = build(checkout(pathlib.Path(tmp)))
        self.assertEqual(rows, [(100, 'West Ronfaure', 10, 0, 7052, 0), (190, "King Ranperre's Tomb", 0, 0, '', 1)])
        self.assertEqual(calendars, [DAYS])

    def test_a_region_case_naming_no_zone_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), zoneutils=ZONEUTILS.replace('WestRonfaure', 'WestRonfaur'))
            with self.assertRaises(zones.ZoneDataError) as raised:
                build(root)
        self.assertIn('WestRonfaur', str(raised.exception))

    def test_a_call_before_the_definition_is_not_the_switch(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp),
                            zoneutils='void Zone()\n{\n    return GetCurrentRegion(ZoneID);\n}\n' + ZONEUTILS)
            rows, _ = build(root)
        self.assertEqual([region for _, _, region, _, _, _ in rows], [10, 0])

    def test_a_short_calendar_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), weather=KEPT_WEATHER.replace(DAYS, DAYS[:-4]))
            with self.assertRaises(zones.ZoneDataError) as raised:
                build(root)
        self.assertIn('calendar 0', str(raised.exception))

    def test_a_calendar_the_weather_file_lacks_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), weather='calendar\tdays\n')
            with self.assertRaises(zones.ZoneDataError) as raised:
                build(root)
        self.assertIn('calendar 0', str(raised.exception))

    def test_a_region_switch_without_its_end_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), zoneutils=ZONEUTILS[:-len('    }\n}\n')])
            with self.assertRaises(zones.ZoneDataError) as raised:
                build(root)
        self.assertIn('GetCurrentRegion', str(raised.exception))

    def test_writes_both_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = pathlib.Path(tmp) / 'out'
            zones.write(out, [(100, 'West Ronfaure', 0, 0, 7052, 0), (999, 'Nowhere', 255, '', '', 1)], [DAYS])
            self.assertEqual((out / 'phoenix_zones.tsv').read_text(encoding='utf-8'),
                             'id\tname\tregion\tcalendar\tfishing\tcity\n100\tWest Ronfaure\t0\t0\t7052\t0\n'
                             '999\tNowhere\t255\t\t\t1\n')
            self.assertEqual((out / 'phoenix_weather.tsv').read_text(encoding='utf-8'),
                             'calendar\tdays\n0\t' + DAYS + '\n')

    @unittest.skipUnless((REAL / 'sql' / 'zone_settings.sql').is_file(), 'no Phoenix checkout')
    def test_the_real_checkout(self):
        rows, calendars = zones.build(REAL, pathlib.Path(__file__).resolve().parent.parent / 'data')
        by_id = {zone: (name, region) for zone, name, region, _, _, _ in rows}
        fishing = {zone: messages for zone, _, _, _, messages, _ in rows}
        city = {zone: kind for zone, _, _, _, _, kind in rows}
        self.assertEqual((city[235], city[100]), (1, 0))  # Bastok Markets, West Ronfaure
        self.assertEqual(sum(city.values()), 43)
        self.assertEqual(city[53], 1)  # Nashmau, a city since live of 2026-12-14
        self.assertEqual(fishing[103], 7254)  # Valkurm Dunes': "You can't fish here." is its first
        self.assertEqual(fishing[190], '')  # no water
        self.assertEqual(len(rows), 300)
        self.assertEqual(len(calendars), 60)
        self.assertEqual(by_id[103], ('Valkurm Dunes', 1))
        self.assertEqual(by_id[190], ("King Ranperre's Tomb", 0))
