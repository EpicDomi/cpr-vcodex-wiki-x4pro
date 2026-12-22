"""Check that the generated translation tables give back every text.

Texts are shared between entries and with English, so each one is looked up the
way I18n::get() does and compared with the YAML files.
"""

import ast
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from gen_i18n import parse_yaml_file  # noqa: E402

TRANSLATIONS = ROOT / "lib/I18n/translations"


def c_string_bytes(literals):
    """Bytes of adjacent C string literals; Python reads the same escapes in a bytes literal."""
    return b"".join(ast.literal_eval("b" + part) for part in re.findall(r'"(?:[^"\\]|\\.)*"', literals))


class I18nTablesTest(unittest.TestCase):
    def test_every_text_is_found(self):
        with tempfile.TemporaryDirectory() as directory:
            subprocess.run([sys.executable, str(ROOT / "scripts/gen_i18n.py"), str(TRANSLATIONS), directory + "/"],
                           check=True, capture_output=True)
            keys_source = (Path(directory) / "I18nKeys.h").read_text(encoding="utf-8")
            source = (Path(directory) / "I18nStrings.cpp").read_text(encoding="utf-8")
        keys = re.findall(r"^\s+(STR_\w+)", keys_source[keys_source.index("enum class StrId"):], re.M)
        self.assertGreater(len(keys), 500)
        tables = re.findall(r"const char STRINGS_(\w+)_DATA\[\] =(.*?);\n\n", source, re.S)
        blobs = {code: c_string_bytes(body) for code, body in tables}
        files = [parse_yaml_file(str(path)) for path in sorted(TRANSLATIONS.glob("*.yaml"))]
        english = next(data for data in files if data["_language_code"] == "EN")
        self.assertEqual(len(blobs), len(files))

        def text_at(code, offset):
            data = blobs[code]
            return data[offset:data.index(b"\0", offset)].decode("utf-8")

        for data in files:
            code = data["_language_code"]
            table = re.search(rf"OFFSETS_{code}\[\] = \{{(.*?)\}};", source, re.S)[1]
            offsets = [int(value) for value in re.findall(r"\d+", table)]
            self.assertEqual(len(offsets), len(keys), code)
            for key, offset in zip(keys, offsets):
                got = text_at("EN" if offset & 0x8000 else code, offset & 0x7FFF)
                self.assertEqual(got, data.get(key) or english[key], f"{code} {key}")


if __name__ == "__main__":
    unittest.main()
