"""Every setting must be both saved to and loaded from settings.json.

JsonSettingsIO names each field by hand, so a setting that is only added to
CrossPointSettings and a menu works until the next restart and is then lost.
"""

from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "src/JsonSettingsIO.cpp").read_text()
HEADER = (ROOT / "src/CrossPointSettings.h").read_text()
WEB_LIST = (ROOT / "src/SettingsList.cpp").read_text()

LOAD = SOURCE.split("bool loadSettingsDirect(", 1)[1].split("// ---- CrossPointState ----", 1)[0]
SAVE = SOURCE.split("bool JsonSettingsIO::saveSettings(", 1)[1].split("bool JsonSettingsIO::loadSettings(", 1)[0]

# Read from older files only, never written again.
LEGACY_FIELDS = {
    "statusBar",
    "frontButtonLayout",
    "statsShortcut",
    "statsShortcutOrder",
    "statsShortcutVisible",
    "timeZonePreset",
}
# Persisted through fork/ReaderSideButtons' KEYS and FIELDS tables.
TABLE_FIELDS = {f"side{side}{gesture}Action" for side in ("Left", "Right") for gesture in ("Tap", "DoubleTap", "LongPress")}


def member_fields():
    body = HEADER.split("class CrossPointSettings {", 1)[1]
    status_bar = body.index("struct StatusBarSpec {")
    body = body[:status_bar] + body[body.index("};", status_bar) :]
    return set(re.findall(r"^  (?:u?int\d+_t|char|bool) (\w+)(?:\[[^\]]+\])? = [^;]+;", body, re.M))


class SettingsPersistence(unittest.TestCase):
    def test_every_field_survives_a_restart(self):
        fields = member_fields() - LEGACY_FIELDS - TABLE_FIELDS
        self.assertGreater(len(fields), 100)
        loaded = set(re.findall(r"\bs\.(\w+)", LOAD))
        saved = set(re.findall(r"\bs\.(\w+)", SAVE))
        self.assertEqual(sorted(fields - saved), [], "never saved")
        self.assertEqual(sorted(fields - loaded), [], "never loaded")

    def test_side_button_tables_are_used_both_ways(self):
        for text in (LOAD, SAVE):
            self.assertIn("readersidebuttons::KEYS[i]", text)
            self.assertIn("readersidebuttons::FIELDS[i]", text)

    def test_saved_keys_are_loaded(self):
        saved = set(re.findall(r'doc\["(\w+)"\]\s*=', SAVE))
        loaded = set(re.findall(r'"(\w+)"', LOAD))
        self.assertEqual(sorted(saved - loaded), [])

    def test_web_settings_use_persisted_fields(self):
        fields = set(re.findall(r"&CrossPointSettings::(\w+)", WEB_LIST))
        self.assertGreater(len(fields), 50)
        saved = set(re.findall(r"\bs\.(\w+)", SAVE)) | TABLE_FIELDS
        self.assertEqual(sorted(fields - saved), [])


if __name__ == "__main__":
    unittest.main()
