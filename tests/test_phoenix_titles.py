import pathlib
import tempfile
import unittest

from tooling import load

titles = load('tools/phoenix/titles.py')

TITLE_YAML = ('# yaml-language-server: $schema=../schemas/enums/_enum.schema.json\n\nmeta:\n  cpp:\n'
              '    underlying: uint16_t\n  lua:\n    table: xi.title\n\nvalues:\n'
              '  none:                                         0 # N/A\n'
              '  sealer_of_the_portal_of_the_gods:            36 # Sealer of the Portal of the Gods\n'
              '  fodderchief_flayer:                           1 # Fodderchief Flayer\n'
              '  behemoths_bane:                               9 # Behemoth\'s Bane\n'
              '  searingstar:                                382 # Searing\u2605Star\n')
REAL = pathlib.Path.home() / '.cache' / 'headsup-phoenix' / 'server'


def checkout(root: pathlib.Path, text: str = TITLE_YAML) -> pathlib.Path:
    path = root / 'data' / 'enums' / 'title.yaml'
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding='utf-8')
    return root


class Build(unittest.TestCase):
    def test_titles_by_number(self):
        with tempfile.TemporaryDirectory() as tmp:
            rows = titles.build(checkout(pathlib.Path(tmp)))
        self.assertEqual(rows, [(1, 'Fodderchief Flayer'), (9, "Behemoth's Bane"),
                                (36, 'Sealer of the Portal of the Gods'), (382, 'Searing\u2605Star')])

    def test_a_title_without_its_name_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), TITLE_YAML.replace(" 9 # Behemoth's Bane", ' 9'))
            with self.assertRaises(titles.TitleDataError) as raised:
                titles.build(root)
        self.assertIn('behemoths_bane', str(raised.exception))

    def test_a_repeated_number_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), TITLE_YAML.replace(' 36 #', ' 1 #'))
            with self.assertRaises(titles.TitleDataError) as raised:
                titles.build(root)
        self.assertIn('1', str(raised.exception))

    def test_a_value_that_is_not_a_number_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), TITLE_YAML.replace(' 36 #', ' fodderchief_flayer #'))
            with self.assertRaises(titles.TitleDataError) as raised:
                titles.build(root)
        self.assertIn('sealer_of_the_portal_of_the_gods', str(raised.exception))

    def test_a_file_with_no_titles_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), TITLE_YAML.split('values:')[0] + 'values:\n')
            with self.assertRaises(titles.TitleDataError):
                titles.build(root)

    def test_writes_the_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = pathlib.Path(tmp) / 'out'
            titles.write(out, [(1, 'Fodderchief Flayer'), (36, 'Sealer of the Portal of the Gods')])
            self.assertEqual((out / 'phoenix_titles.tsv').read_text(encoding='utf-8'),
                             'id\tname\n1\tFodderchief Flayer\n36\tSealer of the Portal of the Gods\n')

    @unittest.skipUnless((REAL / 'data' / 'enums' / 'title.yaml').is_file(), 'no Phoenix checkout')
    def test_the_real_checkout(self):
        by_id = dict(titles.build(REAL))
        self.assertEqual(len(by_id), 1101)
        self.assertEqual(by_id[206], 'New Adventurer')
        self.assertEqual(by_id[9], "Behemoth's Bane")
