import contextlib
import io
import pathlib
import tempfile
import unittest

from tooling import ROOT, load

gen = load('tools/gen_durations.py')

DURATIONS = 'spell\tseconds\n43\t1800\n58\t120\n'
# Curaga and Diaga as Phoenix's spell_list has them: 10 yalms in tenths, self and party (3) and enemies (4).
AREAS = 'spell\tradius\ttargets\n7\t100\t3\n33\t100\t4\n'


class Generate(unittest.TestCase):
    def test_spells_in_order(self):
        self.assertIn('    {43, 1800},\n    {58, 120},\n', gen.generate(gen.parse(DURATIONS)))

    def test_a_file_without_its_header_is_an_error(self):
        with self.assertRaises(gen.DataError):
            gen.parse(DURATIONS.replace('spell\tseconds', 'id\tseconds'))
        with self.assertRaises(gen.DataError):
            gen.parse('')

    def test_a_spell_out_of_order_or_again_is_an_error(self):
        with self.assertRaises(gen.DataError) as raised:
            gen.parse(DURATIONS + '44\t1800\n')
        self.assertIn('line 4', str(raised.exception))
        with self.assertRaises(gen.DataError):
            gen.parse(DURATIONS + '58\t60\n')

    def test_a_row_the_plugin_cannot_hold_is_an_error(self):
        for row in ['x\t60\n', '59\n', '59\t\n', '59\t60\t1\n', '59\t0\n', '59\t65536\n', '65536\t60\n']:
            with self.assertRaises(gen.DataError, msg=row):
                gen.parse(DURATIONS + row)

    def test_spell_areas_in_order(self):
        rows = gen.parse(AREAS, gen.AREAS)
        self.assertIn('    {7, 100, 3},\n    {33, 100, 4},\n', gen.generate(rows, gen.AREAS))

    def test_an_area_row_without_its_three_numbers_is_an_error(self):
        for row in ['34\t100\n', '34\t0\t4\n', '34\t100\t4\t1\n']:
            with self.assertRaises(gen.DataError, msg=row):
                gen.parse(AREAS + row, gen.AREAS)
        with self.assertRaises(gen.DataError):
            gen.parse(DURATIONS, gen.AREAS)


class Check(unittest.TestCase):
    """refresh.sh checks a refresh's durations with the generator's own rules before they reach data/."""

    def check(self, text: str, areas: str = AREAS) -> int:
        generated = ROOT / 'src' / 'generated' / 'spell_durations.inc'
        before = generated.read_bytes() if generated.is_file() else None
        with tempfile.TemporaryDirectory() as tmp:
            (pathlib.Path(tmp) / 'phoenix_spell_durations.tsv').write_text(text, encoding='utf-8')
            (pathlib.Path(tmp) / 'phoenix_spell_areas.tsv').write_text(areas, encoding='utf-8')
            with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
                status = gen.main(['gen_durations.py', '--check', tmp])
        self.assertEqual(generated.read_bytes() if generated.is_file() else None, before)  # writes nothing
        return status

    def test_a_good_file_passes_and_a_bad_one_fails(self):
        self.assertEqual(self.check(DURATIONS), 0)
        self.assertEqual(self.check(DURATIONS + '1\t60\n'), 1)  # out of order
        self.assertEqual(self.check(DURATIONS, AREAS + '1\t100\t4\n'), 1)


if __name__ == '__main__':
    unittest.main()
