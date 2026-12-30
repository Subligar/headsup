import contextlib
import io
import pathlib
import tempfile
import unittest

from tooling import ROOT, load

gen = load('tools/gen_skill_caps.py')

RANKS = 'skill\tjob\trank\n3\t1\t3\n3\t13\t2\n6\t1\t1\n9\t13\t1\n'
CAPS = 'level\t1\t2\t3\n1\t6\t6\t5\n2\t9\t8\t7\n'


class Generate(unittest.TestCase):
    def test_the_table_holds_the_files_numbers(self):
        text = gen.generate(gen.parse_ranks(RANKS), gen.parse_caps(CAPS))
        self.assertIn('    {3, 1, 3},\n    {3, 13, 2},\n    {6, 1, 1},\n    {9, 13, 1},\n', text)
        self.assertIn('kSkillCaps[][3] = {\n    {6, 6, 5},\n    {9, 8, 7},\n};', text)

    def test_ranks_out_of_order_are_an_error(self):
        with self.assertRaises(gen.DataError):
            gen.parse_ranks(RANKS + '6\t1\t2\n')

    def test_a_missing_level_is_an_error(self):
        with self.assertRaises(gen.DataError) as raised:
            gen.parse_caps(CAPS.replace('\n2\t', '\n3\t'))
        self.assertIn('line 3', str(raised.exception))

    def test_a_rank_the_caps_lack_is_an_error(self):
        with self.assertRaises(gen.DataError):
            gen.generate(gen.parse_ranks(RANKS + '9\t20\t4\n'), gen.parse_caps(CAPS))


class Check(unittest.TestCase):
    """refresh.sh checks a Phoenix refresh's skill files with the generator's own rules before they reach data/."""

    def check(self, ranks: str, caps: str) -> int:
        generated = ROOT / 'src' / 'generated' / 'skill_caps.inc'
        before = generated.read_bytes() if generated.is_file() else None
        with tempfile.TemporaryDirectory() as tmp:
            (pathlib.Path(tmp) / 'phoenix_skill_ranks.tsv').write_text(ranks, encoding='utf-8')
            (pathlib.Path(tmp) / 'phoenix_skill_caps.tsv').write_text(caps, encoding='utf-8')
            with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
                status = gen.main(['gen_skill_caps.py', '--check', tmp])
        self.assertEqual(generated.read_bytes() if generated.is_file() else None, before)  # writes nothing
        return status

    def test_files_the_plugin_can_use_pass(self):
        self.assertEqual(self.check(RANKS, CAPS), 0)

    def test_a_changed_file_fails(self):
        self.assertEqual(self.check(RANKS, CAPS.replace('\n2\t', '\n3\t')), 1)  # level 2 missing
        self.assertEqual(self.check(RANKS.replace('\t3\n', '\t4\n'), CAPS), 1)  # a rank with no caps
        self.assertEqual(self.check(RANKS, CAPS.replace('\t7\n', '\tseven\n')), 1)


if __name__ == '__main__':
    unittest.main()
