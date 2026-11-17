"""Focused checks for formats shared by the Python generator and native loader."""
import struct
import unittest

from catalog import (compile_catalog, decode_c, invariant, markup, ordinal, rc_display_tokens, resource_name,
                     resource_blocks, runtime_strings, tokenize, translated_resource)
from bootstrap import render


class ExtractionTests(unittest.TestCase):
    def test_wide_concatenation_comments_and_escapes(self):
        source = r'''PhTranslate(L"Hello " /* L"not text" */ L"world\n\x0041" L"B"); // L"ignored"'''
        strings = runtime_strings(source)
        self.assertEqual([token.value for token, _ in strings], ["Hello world\nAB"])
        self.assertEqual(decode_c(r'\101\u00e9\U0001f600'), "Aé😀")

    def test_registry_command_fragments_are_not_ui(self):
        source = r'''PhInitFormatS(&format[0], L"wslpath -a -u ");
        PH_STRINGREF_INIT(L"Software\\Microsoft\\Windows NT");
        PhSetDialogItemText(hwnd, IDC_TEXT, L"A visible label");'''
        self.assertEqual([token.value for token, _ in runtime_strings(source, False)], ["A visible label"])

    def test_display_only_constant_marker(self):
        source = 'static PCWSTR object = PH_UI_TEXT(L"the selected services");'
        self.assertEqual([token.value for token, _ in runtime_strings(source)], ["the selected services"])

    def test_nested_ui_format_and_not_comments(self):
        source = r'''PhSetWindowText(hwnd, PhFormatString(L"Process %lu: %s", pid, name)->Buffer);
        // PhTranslate(L"comment")
        PCWSTR setting = L"SettingKey";'''
        self.assertEqual([token.value for token, _ in runtime_strings(source)], ["Process %lu: %s"])

    def test_nested_setting_getter_is_data(self):
        source = 'PhSetDialogItemText(hwnd, IDC_EDIT, PhaGetStringSetting(L"DbgHelpSearchPath")->Buffer);'
        self.assertEqual(runtime_strings(source), [])

    def test_resource_caption_preserves_font_and_class(self):
        source = '''IDD_TEST DIALOGEX 0, 0, 100, 50
STYLE WS_CHILD
CAPTION "Title"
FONT 8, "MS Shell Dlg", 400, 0, 1
BEGIN
 CONTROL "Push",IDC_BUTTON,"Button",BS_PUSHBUTTON,2,2,40,14
END
IDD_TEST, DIALOG
BEGIN
END'''
        blocks = resource_blocks(source)
        self.assertEqual(len(blocks), 1)
        self.assertEqual([token.value for token in rc_display_tokens(source[:blocks[0][3]], "DIALOGEX")], ["Title", "Push"])
        output = translated_resource(source[:blocks[0][3]], "DIALOGEX", {"Title": "عنوان", "Push": "اضغط"}, "ar")
        self.assertIn('FONT 8, "MS Shell Dlg", 400, 0, 1', output)
        self.assertIn('IDC_BUTTON,"Button",BS_PUSHBUTTON', output)
        self.assertIn("0x00400000L | 0x00002000L", output)
        self.assertNotIn('"Title"', output)

    def test_rc_double_quotes_and_literal_captions(self):
        block = 'ID_MENU MENU\nBEGIN\n POPUP "A ""quoted"" menu"\n BEGIN\n MENUITEM "Exit\\tAlt+F4",ID_EXIT\n END\nEND'
        self.assertEqual([token.value for token in rc_display_tokens(block, "MENU")], ['A "quoted" menu', "Exit\tAlt+F4"])

    def test_numeric_resource_id_and_keyword_caption(self):
        source = '123 DIALOGEX 0,0,100,50\nSTYLE WS_CHILD\nCAPTION "BEGIN"\nFONT 8,"MS Shell Dlg"\nBEGIN\nEND'
        self.assertEqual(resource_blocks(source), [("123", "DIALOGEX", 0, len(source))])

    def test_command_fragments_are_never_display_tables(self):
        source = r'''PH_STRINGREF_INIT(L" -kx"); PH_STRINGREF_INIT(L"\" -ras \"");'''
        self.assertEqual(runtime_strings(source), [])


class CatalogTests(unittest.TestCase):
    def test_native_resource_names_are_unquoted_canonical_identifiers(self):
        self.assertEqual(resource_name("ja"), "PH_TRANSLATION_JA")
        self.assertEqual(resource_name("zh-CN"), "PH_TRANSLATION_ZH_CN")
        self.assertEqual(resource_name("pt-BR"), "PH_TRANSLATION_PT_BR")

    def test_binary_offsets_and_utf16_order(self):
        messages = {"\ue000": "private", "\U00010000": "supplementary", "A": "one"}
        data = compile_catalog(messages)
        self.assertEqual(data[:4], b"PHL1")
        self.assertEqual(struct.unpack_from("<III", data, 4), (1, 3, 0))
        decoded = []
        for index in range(3):
            offset, target = struct.unpack_from("<II", data, 16 + index * 8)
            self.assertGreaterEqual(offset, 40)
            self.assertEqual(offset % 2, 0)
            end = offset
            while data[end:end + 2] != b"\0\0": end += 2
            decoded.append(data[offset:end].decode("utf-16-le"))
        self.assertEqual(decoded, ["A", "\U00010000", "\ue000"])

    def test_markup_preserves_format_order_and_shortcut(self):
        source = "&Copy %I64u %.*s %1!ws! %% %Ix %Iu\bCtrl+C"
        translated = "Copier %I64u %.*s %1!ws! %% %Ix %Iu(&C)\bCtrl+C"
        self.assertEqual(markup(source), markup(translated))
        self.assertNotEqual(markup(source), markup(translated.replace("%I64u %.*s", "%.*s %I64u")))

    def test_render_preserves_fragment_whitespace(self):
        source = " %s bytes "
        result = render(source, "ja", {"bytes": "バイト"}, {})
        self.assertEqual(result, " %s バイト ")
        self.assertEqual(markup(source), markup(result))

    def test_nul_is_rejected(self):
        with self.assertRaises(ValueError): compile_catalog({"word": "bad\0target"})

    def test_english_filler_is_not_an_invariant(self):
        policy = {"internal": [], "symbols": [], "units": [], "cognates": {"de": ["Name"]}}
        self.assertTrue(invariant("CPU 0", "ja", policy))
        self.assertTrue(invariant("Name:", "de", policy))
        self.assertFalse(invariant("Name:", "ja", policy))
        self.assertFalse(invariant("This sentence is still English.", "ja", policy))
        self.assertFalse(invariant("THIS SENTENCE IS STILL ENGLISH.", "ja", policy))


if __name__ == "__main__": unittest.main()
