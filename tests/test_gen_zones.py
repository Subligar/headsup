import contextlib
import io
import pathlib
import tempfile
import unittest

from tooling import ROOT, load

gen = load('tools/gen_zones.py')

ZONES = 'id\tname\tregion\tweather\tfishing\tcity\n1\tKing Ranperre\'s Tomb\t0\t\t\t1\n0\tValkurm Dunes\t1\tbase_13\t7041\t0\n'
# Two pools: one of clear weather and clouds, which only follow sunshine, two days of two times each; one of darkness
# alone, a day of one time.
POOLS = ('pool\tfirst_roll\tinitial\tweather\tduration\tspan\tafter\tweights\n'
         'base_13\t0\t2\t0\t120\t180\t\t1,2/3,4\n'
         'base_13\t0\t2\t2\t120\t240\t1\t5,6/7,255\n'
         'zilart_02\t34749\t19\t19\t1440\t1\t\t9\n')


class Generate(unittest.TestCase):
    def test_zones_name_their_pool_by_its_place(self):
        text = gen.generate(gen.parse_zones(ZONES), gen.parse_pools(POOLS))
        self.assertIn('const ZoneRecord kZones[] = {\n    {"Valkurm Dunes", 1, 0, 7041, false},\n'
                      '    {"King Ranperre\'s Tomb", 0, 255, 0, true},\n};', text)
        self.assertIn('static_assert(kUnknownRegion == 255', text)
        self.assertIn('static_assert(kNoWeatherPool == 255', text)
        self.assertIn('constexpr size_t kRegionCount = 46;', text)

    def test_pools_keep_their_weathers_durations_followers_and_weights(self):
        text = gen.generate_pools(gen.parse_pools(POOLS))
        self.assertIn('const uint8_t kWeights0_0[] = {1, 2, 3, 4};\nconst uint8_t kWeights0_1[] = {5, 6, 7, 255};\n'
                      'const PooledWeather kPooled0[] = {\n'
                      '    {Weather{0}, 120, 180, 0xffffffffu, kWeights0_0},\n'
                      '    {Weather{2}, 120, 240, 0x00000002u, kWeights0_1},\n};', text)
        self.assertIn('const WeatherPool kWeatherPools[] = {\n    {"base_13", 0, Weather{2}, 2, 2, kPooled0},\n'
                      '    {"zilart_02", 34749, Weather{19}, 1, 1, kPooled1},\n};', text)
        self.assertIn('static_assert(kWeatherCount == 20', text)

    def test_a_zone_naming_a_pool_the_weather_lacks_is_an_error(self):
        with self.assertRaises(gen.DataError) as raised:
            gen.generate(gen.parse_zones(ZONES.replace('base_13', 'base_14')), gen.parse_pools(POOLS))
        self.assertIn('base_14', str(raised.exception))

    def test_more_pools_than_a_byte_tells_apart_from_none_is_an_error(self):
        many = POOLS + ''.join(f'pool_{n:03}\t0\t0\t0\t1\t1\t\t1\n' for n in range(253))
        gen.generate(gen.parse_zones(ZONES), gen.parse_pools(many[:many.rindex('pool_252')]))
        with self.assertRaises(gen.DataError) as raised:
            gen.generate(gen.parse_zones(ZONES), gen.parse_pools(many))
        self.assertIn('255', str(raised.exception))

    def test_a_missing_zone_id_is_an_error(self):
        with self.assertRaises(gen.DataError) as raised:
            gen.generate(gen.parse_zones(ZONES.replace('\n1\t', '\n2\t')), gen.parse_pools(POOLS))
        self.assertIn('zone 1', str(raised.exception))

    def test_a_repeated_zone_is_an_error(self):
        with self.assertRaises(gen.DataError):
            gen.parse_zones(ZONES + '0\tAgain\t1\tbase_13\t\t0\n')

    def test_a_file_without_its_header_is_an_error(self):
        with self.assertRaises(gen.DataError):
            gen.parse_zones(ZONES.replace('id\tname', 'zone\tname'))
        with self.assertRaises(gen.DataError):
            gen.parse_pools(POOLS.replace('pool\tfirst_roll', 'calendar\tfirst_roll'))

    def test_a_region_phoenix_does_not_have_is_an_error(self):
        self.assertEqual(gen.parse_zones(ZONES.replace('\t1\tbase_13', '\t45\tbase_13'))[0]['region'], 45)  # East Ulbuka
        with self.assertRaises(gen.DataError):
            gen.parse_zones(ZONES.replace('\t1\tbase_13', '\t46\tbase_13'))

    def test_a_pool_the_plugin_cannot_roll_is_an_error(self):
        for broken in [
            POOLS + 'base_13\t0\t2\t6\t120\t180\t\t1,2/3,4\n',  # its rows apart
            POOLS.replace('base_13\t0\t2\t2', 'base_13\t5\t2\t2'),  # another first roll
            POOLS.replace('base_13\t0\t2\t2', 'base_13\t0\t0\t2'),  # another first weather
            POOLS.replace('base_13\t0\t2\t2', 'base_13\t0\t2\t0'),  # a weather twice
            POOLS.replace('base_13\t0\t2\t0\t120\t180\t\t1,2/3,4\nbase_13\t0\t2\t2\t120\t240\t1\t5,6/7,255\n',
                          'base_13\t0\t2\t2\t120\t240\t1\t5,6/7,255\nbase_13\t0\t2\t0\t120\t180\t\t1,2/3,4\n'),  # out of order
            POOLS.replace('\t2\t2\t120', '\t2\t20\t120'),  # a weather past the last
            POOLS.replace('\t1\t\t9', '\t1\t20\t9'),  # following one past the last
            POOLS.replace('120\t180', '0\t180'),  # no duration
            POOLS.replace('1440\t1', '1440\t0'),  # no span
            POOLS.replace('5,6/7,255', '5,6/7'),  # a short row
            POOLS.replace('5,6/7,255', '5,6'),  # fewer rows than the pool's other weather
            POOLS.replace('\t9\n', '\t9/9/9/9/9/9/9\n'),  # seven rows, which do not split the year
            POOLS.replace('\t9\n', '\t9,9,9,9,9,9,9\n'),  # seven times, which do not split the day
            POOLS.replace('7,255', '7,256'),  # a weight past a byte
            POOLS.replace('34749\t19\t19', '34749\t18\t19'),  # a first weather the pool lacks
            POOLS.replace('5,6/7,255', '5,6/7,x'),
        ]:
            with self.subTest(broken=broken), self.assertRaises(gen.DataError):
                gen.parse_pools(broken)


class Check(unittest.TestCase):
    """refresh.sh checks a Phoenix refresh's zone files with the generator's own rules before they reach data/."""

    def check(self, zones: str, weather: str) -> int:
        generated = [ROOT / 'src' / 'generated' / name for name in ('zones.inc', 'weather.inc')]
        before = [path.read_bytes() if path.is_file() else None for path in generated]
        with tempfile.TemporaryDirectory() as tmp:
            (pathlib.Path(tmp) / 'phoenix_zones.tsv').write_text(zones, encoding='utf-8')
            (pathlib.Path(tmp) / 'phoenix_weather.tsv').write_text(weather, encoding='utf-8')
            with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
                status = gen.main(['gen_zones.py', '--check', tmp])
        self.assertEqual([path.read_bytes() if path.is_file() else None for path in generated], before)  # writes nothing
        return status

    def test_files_the_plugin_can_use_pass(self):
        self.assertEqual(self.check(ZONES, POOLS), 0)

    def test_what_only_the_generator_checks_fails(self):
        self.assertEqual(self.check(ZONES.replace('\n1\t', '\n2\t'), POOLS), 1)  # zone 1 missing
        self.assertEqual(self.check(ZONES.replace('base_13', 'base_14'), POOLS), 1)  # a pool the weather lacks

    def test_a_missing_file_fails(self):
        with tempfile.TemporaryDirectory() as tmp:
            with contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(gen.main(['gen_zones.py', '--check', tmp]), 1)
