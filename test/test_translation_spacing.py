"""Preserve the English string boundaries used by assembled UI labels."""
from pathlib import Path
import re
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from gen_i18n import parse_yaml_file


class TranslationSpacingTest(unittest.TestCase):
    def test_localized_string_boundaries_match_english(self):
        directory = ROOT / "lib/I18n/translations"
        english = parse_yaml_file(str(directory / "english.yaml"))
        for path in sorted(directory.glob("*.yaml")):
            language = path.stem
            translated = parse_yaml_file(str(path))
            for key, source in english.items():
                if not key.startswith("STR_") or key not in translated:
                    continue
                if (language, key) == ("hebrew", "STR_TO_PREFIX"):
                    continue  # the Hebrew preposition joins the next word
                with self.subTest(language=language, key=key):
                    target = translated[key]
                    self.assertEqual(len(source) - len(source.lstrip()), len(target) - len(target.lstrip()))
                    self.assertEqual(len(source) - len(source.rstrip()), len(target) - len(target.rstrip()))

    def test_no_text_was_lost_to_a_wrong_encoding(self):
        for path in sorted((ROOT / "lib/I18n/translations").glob("*.yaml")):
            for key, text in parse_yaml_file(str(path)).items():
                with self.subTest(language=path.stem, key=key):
                    # A lost letter leaves "?" inside or at the start of a word.
                    self.assertNotRegex(text, r"\?\?|\w\?\w" if text != "?123" else r"\?\?")

    def test_format_placeholders_match_english(self):
        directory = ROOT / "lib/I18n/translations"
        placeholder = re.compile(r"%(?:[-0-9.]*(?:l|ll|z)?[a-zA-Z]|%)")
        english = parse_yaml_file(str(directory / "english.yaml"))
        for path in sorted(directory.glob("*.yaml")):
            for key, text in parse_yaml_file(str(path)).items():
                if key not in english or not placeholder.search(english[key]):
                    continue
                with self.subTest(language=path.stem, key=key):
                    self.assertEqual(placeholder.findall(text), placeholder.findall(english[key]))


if __name__ == "__main__":
    unittest.main()
