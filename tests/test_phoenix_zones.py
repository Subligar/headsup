import pathlib
import tempfile
import unittest

from tooling import load

zones = load('tools/phoenix/zones.py')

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
WEATHER_ENUM = 'values:\n  none:           0\n  sunshine:       1\n  clouds:         2\n  fog:            3\n'
# Its weathers out of order: the server sorts them, and the order picks the weather.
WEATHER_YAML = '''# yaml-language-server: $schema=schemas/weather.schema.json

meta:
  enum:
    - cpp:
        underlying: uint16_t

weather:
  # west_ronfaure, king_ranperres_tomb
  base_01:
    id:              1
    rolls:           [0, 14656]
    initial_weather: clouds
    weathers:
      clouds:
        duration: {base: 120, span: 240}
        fade:     {base: 6, span: 24}
        after:    [sunshine, none]
        weights:
          0:   [57, 62]
          180: [52, 58]
      none:
        duration: {base: 120, span: 180}
        fade:     {base:   6, span:  24}
        weights:
          0:   [22, 30]
          180: [24, 29]
'''
WEST_RONFAURE_IDS = ('zones[xi.zone.WEST_RONFAURE] =\n{\n    text =\n    {\n'
                     '        FISHING_MESSAGE_OFFSET        = 7052, -- You can\'t fish here.\n    },\n}\n')
CITY_YAML = '# yaml-language-server: $schema=../../schemas/zone.schema.json\n\ntype: [city]\nmisc: [mog]\n'
OUTDOORS_YAML = 'type: [outdoors]\nmisc: [mazurka]\nweather: base_01\n'
REAL = pathlib.Path.home() / '.cache' / 'headsup-phoenix' / 'server'


def checkout(root: pathlib.Path, weather: str = WEATHER_YAML, zoneutils: str = ZONEUTILS,
             outdoors: str = OUTDOORS_YAML) -> pathlib.Path:
    for relative, text in [('sql/zone_settings.sql', SETTINGS), ('data/weather.yaml', weather),
                           ('data/enums/weather.yaml', WEATHER_ENUM),
                           ('data/enums/zone.yaml', ZONE_YAML), ('data/enums/region.yaml', REGION_YAML),
                           ('src/map/utils/zoneutils.cpp', zoneutils),
                           ('scripts/zones/West_Ronfaure/IDs.lua', WEST_RONFAURE_IDS),
                           ('data/zones/west_ronfaure/zone.yaml', outdoors),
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


class Build(unittest.TestCase):
    def test_zones_get_names_regions_and_their_weather_pools(self):
        with tempfile.TemporaryDirectory() as tmp:
            rows, pools = zones.build(checkout(pathlib.Path(tmp)))
        self.assertEqual(rows, [(100, 'West Ronfaure', 10, 'base_01', 7052, 0),
                                (190, "King Ranperre's Tomb", 0, '', '', 1)])
        self.assertEqual(pools, {'base_01': {'first': 0, 'initial': 2, 'weathers': {
            0: {'duration': [120, 180], 'after': [], 'weights': {0: [22, 30], 180: [24, 29]}},
            2: {'duration': [120, 240], 'after': [0, 1], 'weights': {0: [57, 62], 180: [52, 58]}}}}})

    def test_a_region_case_naming_no_zone_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), zoneutils=ZONEUTILS.replace('WestRonfaure', 'WestRonfaur'))
            with self.assertRaises(zones.ZoneDataError) as raised:
                zones.build(root)
        self.assertIn('WestRonfaur', str(raised.exception))

    def test_a_call_before_the_definition_is_not_the_switch(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp),
                            zoneutils='void Zone()\n{\n    return GetCurrentRegion(ZoneID);\n}\n' + ZONEUTILS)
            rows, _ = zones.build(root)
        self.assertEqual([region for _, _, region, _, _, _ in rows], [10, 0])

    def test_a_pool_the_weather_file_lacks_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), outdoors=OUTDOORS_YAML.replace('base_01', 'base_02'))
            with self.assertRaises(zones.ZoneDataError) as raised:
                zones.build(root)
        self.assertIn('base_02', str(raised.exception))

    def test_a_pool_the_plugin_cannot_roll_is_an_error(self):
        for broken in [WEATHER_YAML.replace('[sunshine, none]', '[sunshine, mist]'),  # a weather of no number
                       WEATHER_YAML.replace('180: [52, 58]', '170: [52, 58]'),  # days not spread over the year
                       WEATHER_YAML.replace('        duration: {base: 120, span: 240}\n', ''),
                       WEATHER_YAML.replace('    initial_weather: clouds\n', ''),
                       'weather:\n']:
            with tempfile.TemporaryDirectory() as tmp, self.subTest(broken=broken):
                root = checkout(pathlib.Path(tmp), weather=broken)
                with self.assertRaises(zones.ZoneDataError):
                    zones.build(root)

    def test_a_region_switch_without_its_end_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), zoneutils=ZONEUTILS[:-len('    }\n}\n')])
            with self.assertRaises(zones.ZoneDataError) as raised:
                zones.build(root)
        self.assertIn('GetCurrentRegion', str(raised.exception))

    def test_writes_both_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = pathlib.Path(tmp) / 'out'
            _, pools = zones.build(checkout(pathlib.Path(tmp)))
            zones.write(out, [(100, 'West Ronfaure', 0, 'base_01', 7052, 0), (999, 'Nowhere', 255, '', '', 1)], pools)
            self.assertEqual((out / 'phoenix_zones.tsv').read_text(encoding='utf-8'),
                             'id\tname\tregion\tweather\tfishing\tcity\n100\tWest Ronfaure\t0\tbase_01\t7052\t0\n'
                             '999\tNowhere\t255\t\t\t1\n')
            self.assertEqual((out / 'phoenix_weather.tsv').read_text(encoding='utf-8'),
                             'pool\tfirst_roll\tinitial\tweather\tduration\tspan\tafter\tweights\n'
                             'base_01\t0\t2\t0\t120\t180\t\t22,30/24,29\n'
                             'base_01\t0\t2\t2\t120\t240\t0,1\t57,62/52,58\n')

    @unittest.skipUnless((REAL / 'sql' / 'zone_settings.sql').is_file(), 'no Phoenix checkout')
    def test_the_real_checkout(self):
        rows, pools = zones.build(REAL)
        by_id = {zone: (name, region) for zone, name, region, _, _, _ in rows}
        fishing = {zone: messages for zone, _, _, _, messages, _ in rows}
        city = {zone: kind for zone, _, _, _, _, kind in rows}
        self.assertEqual((city[235], city[100]), (1, 0))  # Bastok Markets, West Ronfaure
        self.assertEqual(sum(city.values()), 43)
        self.assertEqual(city[53], 1)  # Nashmau, a city since live of 2026-12-14
        self.assertEqual(fishing[103], 7254)  # Valkurm Dunes': "You can't fish here." is its first
        self.assertEqual(fishing[190], '')  # no water
        self.assertEqual(len(rows), 300)
        # Phoenix's weather_dataset_tests.cpp: 76 pools, 13 of them of one weather; Ronfaure's.
        self.assertEqual(len(pools), 76)
        self.assertEqual(sum(len(pool['weathers']) == 1 for pool in pools.values()), 13)
        ronfaure = pools['base_01']
        self.assertEqual((ronfaure['first'], ronfaure['initial'], len(ronfaure['weathers'])), (0, 2, 4))
        self.assertEqual(ronfaure['weathers'][2]['duration'], [120, 240])
        self.assertEqual(ronfaure['weathers'][2]['after'], [1])
        self.assertEqual(len(ronfaure['weathers'][2]['weights']), 12)
        self.assertEqual(len(pools['base_07']['weathers'][0]['weights']), 72)
        self.assertEqual({zone: pool for zone, _, _, pool, _, _ in rows}[100], 'base_01')
        self.assertEqual(sum(pool != '' for _, _, _, pool, _, _ in rows), 298)  # all but two have a zone.yaml
        self.assertEqual(by_id[103], ('Valkurm Dunes', 1))
        self.assertEqual(by_id[190], ("King Ranperre's Tomb", 0))
