"""Keep source migration away from persistent keys and executable protocols."""
from pathlib import Path
import importlib.util
import re
import unittest

ROOT = Path(__file__).resolve().parents[3]
SPEC = importlib.util.spec_from_file_location("mark_ui_strings", ROOT / "tools/localization/mark_ui_strings.py")
MARKER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MARKER)


class UIBoundaries(unittest.TestCase):
    def test_labels_are_marked_and_nested_setting_keys_are_preserved(self):
        value = 'PhSetDialogItemText(window, IDC_TEXT, L"Language:");'
        self.assertIn('PhTranslate(L"Language:")', MARKER.mark(value)[0])
        value = 'PhSetDialogItemText(window, IDC_TEXT, PhaGetStringSetting(L"FontQuality")->Buffer);'
        self.assertEqual(MARKER.mark(value)[0], value)

    def test_protocols_and_identifiers_are_not_marked(self):
        values = [
            'PhFormatString(L"SELECT %s FROM Service WHERE Name = %s", a, b);',
            'PhInitFormatS(&format[0], L"{\\"hash\\":\\"");',
            'PhInitFormatS(&format[0], L"SiMutant_");',
            'PhInitFormatS(&format[0], L"SiViewerMutant_");',
            'PhInitFormatS(&format[0], L".txt");',
            'PhFormatString(L"https://example.test/query?name=%s", a);',
        ]
        for value in values:
            with self.subTest(source=value):
                self.assertEqual(MARKER.mark(value)[0], value)

    def test_actual_sources_have_no_known_protocol_or_mutex_markers(self):
        bad = re.compile(r'PhTranslate\(L"(?:SELECT .+? FROM |Si\w*Mutant_|SystemInformer_|\.txt"|[{,]\\")')
        for folder in ("SystemInformer", "plugins", "tools/peview"):
            for source in (ROOT / folder).rglob("*.c"):
                if "obj" in source.parts or "bin" in source.parts:
                    continue
                with self.subTest(file=source.relative_to(ROOT)):
                    self.assertIsNone(bad.search(source.read_text(encoding="utf-8-sig")))


if __name__ == "__main__":
    unittest.main()
