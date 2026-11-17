"""Guard real wizard routing without invoking install/update/uninstall workers."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[3]
SOURCE = (ROOT / "tools/CustomSetupTool/wizard.c").read_text(encoding="utf-8-sig")


class WizardNavigation(unittest.TestCase):
    def test_named_routes_select_the_matching_actual_page(self):
        indices = dict(re.findall(r"#define SETUP_WIZARD_(\w+)_PAGE_INDEX\s+(\d+)", SOURCE))
        templates = dict(re.findall(
            r"pages\[(\d+)\]\.pResource = SetupLoadLocalizedPage\((IDD_\w+),", SOURCE
        ))
        for name, index in indices.items():
            with self.subTest(route=name):
                self.assertEqual(templates[index], "IDD_" + name)
        self.assertNotIn("PARTNER", indices)
        self.assertEqual(len(templates), 7)
        self.assertEqual(set(templates), {str(i) for i in range(len(templates))})

    def test_shortcuts_next_enters_installation(self):
        start = SOURCE.index("INT_PTR CALLBACK SetupShortcutsPageDlgProc(")
        end = SOURCE.index("INT_PTR CALLBACK SetupUninstallPageDlgProc(", start)
        body = SOURCE[start:end]
        self.assertIn(
            "PropSheet_SetCurSel(context->ParentWindowHandle, NULL, SETUP_WIZARD_INSTALL_PAGE_INDEX);",
            body,
        )

    def test_update_uninstall_and_result_routes_are_explicit(self):
        self.assertTrue(re.search(r"SetupMode == SetupCommandUpdate\)\s*\{\s*header.nStartPage = SETUP_WIZARD_INSTALL_PAGE_INDEX;", SOURCE))
        self.assertTrue(re.search(r"SetupMode == SetupCommandUninstall\)\s*\{\s*header.nStartPage = SETUP_WIZARD_UNINSTALL_PAGE_INDEX;", SOURCE))
        self.assertTrue(re.search(r"case SETUP_SHOWFINAL:\s*(?:case \w+:\s*)*\{\s*PropSheet_SetCurSel\([^;]+SETUP_WIZARD_COMPLETED_PAGE_INDEX", SOURCE))
        self.assertTrue(re.search(r"case SETUP_SHOWERROR:\s*(?:case \w+:\s*)*\{\s*PropSheet_SetCurSel\([^;]+SETUP_WIZARD_ERROR_PAGE_INDEX", SOURCE))


if __name__ == "__main__":
    unittest.main()
