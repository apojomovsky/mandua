"""Tests the files of translations. Usage: translations.py"""

import pathlib
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))
import translations  # noqa: E402

HEADER = 'msgid ""\nmsgstr ""\n"Language: es\\n"\n"MIME-Version: 1.0\\n"\n'
FILE = f"""# What a translator has to know.
{HEADER}
#: apps/a.cc
#: core/b.cc
msgid "Note"
msgstr "Nota"

# As in a kitchen.
#: apps/a.cc
#, fuzzy
msgid "Say \\"{{0}}\\""
msgstr "Di \\"{{0}}\\""

#: apps/a.cc
msgid ""
"one\\n"
"two"
msgstr ""
"uno\\n"
"dos"

#: apps/a.cc
msgid "⏎ open"
msgstr ""
"""


class Files(unittest.TestCase):
    def test_a_file_is_read_and_written_alike(self):
        header, entries = translations.read(FILE)
        self.assertEqual(translations.write(header, entries), FILE)
        self.assertEqual(translations.write(header, entries[::-1]), FILE)
        self.assertEqual(entries[0].places, ("apps/a.cc", "core/b.cc"))
        self.assertEqual(entries[1].notes, ("# As in a kitchen.",))
        self.assertEqual(entries[2].other, "uno\ndos")

    def test_what_editors_write_is_read(self):
        _, entries = translations.read(
            HEADER + '#, c-format, fuzzy\n#| msgid "Old"\nmsgid "a "\n"long one"\n'
            'msgstr "una "\n"larga"\n\n#~ msgid "Gone"\n#~ msgstr "Ya no"\n')
        self.assertEqual([(e.english, e.other, e.fuzzy) for e in entries],
                         [("a long one", "una larga", True)])

    def test_only_what_is_ready_is_in_the_table(self):
        _, entries = translations.read(FILE)
        table = translations.table(entries, "kTexts")
        self.assertIn('Translation kTexts[] = {\n    {"Note", "Nota"},\n'
                      '    {"one\\ntwo", "uno\\ndos"},\n};', table)

    def test_mistakes_are_told_with_their_place(self):
        for wrong, told in (
            (HEADER + 'msgid "a"\nmsgstr "b\n', "not understood"),
            (HEADER + 'msgid "a"\nmsgstr[0] "b"\n', "not understood"),
            (HEADER + 'msgid "a"\n\nmsgid "b"\nmsgstr "c"\n', ":5: a text without msgstr"),
            (HEADER + 'msgstr "b"\n', "without msgid"),
            (HEADER + 'msgid "a"\nmsgstr "\\q"\n', "nobody knows"),
            (HEADER + 'msgid "a"\nmsgstr "b"\n\nmsgid "a"\nmsgstr "c"\n', "twice"),
            ('msgid "a"\nmsgstr "b"\n', "header"),
            ("", "header"),
        ):
            with self.subTest(wrong), self.assertRaisesRegex(ValueError, told):
                translations.read(wrong, "es.po")


if __name__ == "__main__":
    unittest.main()
