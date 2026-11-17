#define UNICODE
#define _UNICODE
#include <windows.h>
#include <stdio.h>
#include <wchar.h>
#include <stdint.h>

#define IDD_WELCOME 103
#define IDC_TITLE 1006
#define IDC_LANGUAGE 1016
#define STYLE_DS_SETFONT 0x00000040UL
#define EXSTYLE_LAYOUTRTL 0x00400000UL
#define EXSTYLE_RTLREADING 0x00002000UL

typedef struct _CURSOR { const BYTE *p; const BYTE *end; } CURSOR;
typedef struct _DIALOG_INFO { DWORD style; DWORD exStyle; WORD itemCount; WCHAR caption[256]; WCHAR title[256]; BOOL languageCombo; BOOL titleControl; WORD comboClass; } DIALOG_INFO;
typedef struct _LOCALE_ROW { const WCHAR *code; WORD langId; BOOL rtl; } LOCALE_ROW;

static const LOCALE_ROW Locales[] = {
    {L"ja",0x0411,FALSE},{L"en",0x0409,FALSE},{L"zh-CN",0x0804,FALSE},
    {L"zh-TW",0x0404,FALSE},{L"zh-HK",0x0c04,FALSE},{L"hi",0x0439,FALSE},
    {L"es",0x0c0a,FALSE},{L"fr",0x040c,FALSE},{L"de",0x0407,FALSE},
    {L"pt-BR",0x0416,FALSE},{L"pt-PT",0x0816,FALSE},{L"ru",0x0419,FALSE},
    {L"ar",0x0401,TRUE},{L"id",0x0421,FALSE},{L"ko",0x0412,FALSE},
    {L"vi",0x042a,FALSE},{L"tr",0x041f,FALSE},{L"it",0x0410,FALSE},
    {L"pl",0x0415,FALSE},{L"cs",0x0405,FALSE},{L"ms",0x043e,FALSE},
    {L"ro",0x0418,FALSE}
};

static BOOL ReadWord(CURSOR *c, WORD *value)
{
    if ((SIZE_T)(c->end - c->p) < sizeof(WORD)) return FALSE;
    memcpy(value, c->p, sizeof(WORD)); c->p += sizeof(WORD); return TRUE;
}
static BOOL ReadDword(CURSOR *c, DWORD *value)
{
    if ((SIZE_T)(c->end - c->p) < sizeof(DWORD)) return FALSE;
    memcpy(value, c->p, sizeof(DWORD)); c->p += sizeof(DWORD); return TRUE;
}
static BOOL ReadStringOrOrdinal(CURSOR *c, WCHAR *text, SIZE_T capacity, WORD *ordinal)
{
    WORD first;
    if (!ReadWord(c, &first)) return FALSE;
    text[0] = 0;
    if (first == 0xffff) {
        if (!ReadWord(c, ordinal)) return FALSE;
        return TRUE;
    }
    *ordinal = 0;
    SIZE_T i = 0;
    if (first) {
        if (capacity > 1) text[i++] = (WCHAR)first;
        while (c->p + sizeof(WCHAR) <= c->end) {
            WORD ch;
            if (!ReadWord(c, &ch)) return FALSE;
            if (!ch) { text[i] = 0; return TRUE; }
            if (i + 1 < capacity) text[i++] = (WCHAR)ch;
        }
        return FALSE;
    }
    text[0] = 0;
    return TRUE;
}
static BOOL ParseWelcomeTemplate(const BYTE *bytes, DWORD size, DIALOG_INFO *info)
{
    CURSOR c = {bytes, bytes + size};
    WORD dlgVer, signature, count, word, ordinal;
    DWORD helpId;
    WCHAR ignored[256], className[256], text[256];
    ZeroMemory(info, sizeof(*info));
    if (!ReadWord(&c, &dlgVer) || !ReadWord(&c, &signature) || signature != 0xffff || dlgVer != 1) return FALSE;
    if (!ReadDword(&c, &helpId) || !ReadDword(&c, &info->exStyle) || !ReadDword(&c, &info->style) || !ReadWord(&c, &count)) return FALSE;
    info->itemCount = count;
    if ((SIZE_T)(c.end - c.p) < 8) return FALSE; c.p += 8; // x, y, cx, cy
    if (!ReadStringOrOrdinal(&c, ignored, ARRAYSIZE(ignored), &ordinal)) return FALSE; // menu
    if (!ReadStringOrOrdinal(&c, ignored, ARRAYSIZE(ignored), &ordinal)) return FALSE; // class
    if (!ReadStringOrOrdinal(&c, info->caption, ARRAYSIZE(info->caption), &ordinal)) return FALSE;
    if (info->style & STYLE_DS_SETFONT) {
        if (!ReadWord(&c, &word) || !ReadWord(&c, &word) || c.p >= c.end) return FALSE;
        c.p++; // italic
        if (c.p >= c.end) return FALSE;
        c.p++; // charset
        if (!ReadStringOrOrdinal(&c, ignored, ARRAYSIZE(ignored), &ordinal)) return FALSE;
    }
    for (WORD i = 0; i < count; i++) {
        DWORD controlHelp, controlEx, controlStyle, controlId;
        c.p = (const BYTE *)(((uintptr_t)c.p + 3) & ~(uintptr_t)3);
        if ((SIZE_T)(c.end - c.p) < 24) return FALSE;
        if (!ReadDword(&c, &controlHelp) || !ReadDword(&c, &controlEx) || !ReadDword(&c, &controlStyle)) return FALSE;
        c.p += 8; // x, y, cx, cy
        if (!ReadDword(&c, &controlId)) return FALSE;
        WORD controlClass = 0;
        if (!ReadStringOrOrdinal(&c, className, ARRAYSIZE(className), &controlClass)) return FALSE;
        if (!ReadStringOrOrdinal(&c, text, ARRAYSIZE(text), &ordinal)) return FALSE;
        if (controlId == IDC_LANGUAGE) { info->languageCombo = TRUE; info->comboClass = controlClass; }
        if (controlId == IDC_TITLE) { info->titleControl = TRUE; wcsncpy_s(info->title, ARRAYSIZE(info->title), text, _TRUNCATE); }
        WORD creationBytes;
        if (!ReadWord(&c, &creationBytes) || (SIZE_T)(c.end - c.p) < creationBytes) return FALSE;
        c.p += creationBytes;
    }
    return TRUE;
}
static BOOL InspectTemplates(const WCHAR *path)
{
    HMODULE module = LoadLibraryExW(path, NULL, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!module) { fwprintf(stderr, L"LoadLibraryEx failed: %lu\n", GetLastError()); return FALSE; }
    BOOL all = TRUE;
    for (SIZE_T i = 0; i < ARRAYSIZE(Locales); i++) {
        const LOCALE_ROW *locale = &Locales[i];
        HRSRC resource = FindResourceExW(module, RT_DIALOG, MAKEINTRESOURCEW(IDD_WELCOME), locale->langId);
        if (!resource) { fwprintf(stderr, L"%ls: welcome resource missing (LANGID %04x)\n", locale->code, locale->langId); all = FALSE; continue; }
        DWORD size = SizeofResource(module, resource);
        HGLOBAL loaded = LoadResource(module, resource);
        const BYTE *data = loaded ? (const BYTE *)LockResource(loaded) : NULL;
        DIALOG_INFO info;
        if (!data || !ParseWelcomeTemplate(data, size, &info)) { fwprintf(stderr, L"%ls: invalid DIALOGEX template\n", locale->code); all = FALSE; continue; }
        BOOL rtl = (info.exStyle & (EXSTYLE_LAYOUTRTL | EXSTYLE_RTLREADING)) == (EXSTYLE_LAYOUTRTL | EXSTYLE_RTLREADING);
        if (!info.languageCombo || !info.titleControl || rtl != locale->rtl) all = FALSE;
        wprintf(L"%ls LANGID=%04x controls=%u combo=%ls title=%ls rtl=%ls\n", locale->code, locale->langId, info.itemCount, info.languageCombo ? L"yes" : L"no", info.title, rtl ? L"yes" : L"no");
    }
    FreeLibrary(module);
    return all;
}

typedef struct _WINDOW_SEARCH { DWORD pid; HWND window; HWND page; HWND combo; HWND title; } WINDOW_SEARCH;
static const WCHAR *ExpectedLanguageNames[] = {
    L"日本語", L"English", L"简体中文", L"繁體中文（台灣）", L"繁體中文（香港）", L"हिन्दी",
    L"Español", L"Français", L"Deutsch", L"Português (Brasil)", L"Português (Portugal)", L"Русский",
    L"العربية", L"Bahasa Indonesia", L"한국어", L"Tiếng Việt", L"Türkçe", L"Italiano", L"Polski",
    L"Čeština", L"Bahasa Melayu", L"Română"
};
static BOOL CALLBACK FindLanguageCombo(HWND hwnd, LPARAM parameter)
{
    WINDOW_SEARCH *search = (WINDOW_SEARCH *)parameter;
    if (GetDlgCtrlID(hwnd) == IDC_LANGUAGE) { search->combo = hwnd; return FALSE; }
    return TRUE;
}
static BOOL CALLBACK FindSetupWindow(HWND hwnd, LPARAM parameter)
{
    WINDOW_SEARCH *search = (WINDOW_SEARCH *)parameter;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != search->pid || !IsWindowVisible(hwnd)) return TRUE;
    WINDOW_SEARCH candidate = {0};
    candidate.pid = search->pid;
    EnumChildWindows(hwnd, FindLanguageCombo, (LPARAM)&candidate);
    if (!candidate.combo) return TRUE;
    search->window = hwnd;
    search->combo = candidate.combo;
    search->page = GetParent(candidate.combo);
    search->title = GetDlgItem(search->page, IDC_TITLE);
    return FALSE;
}
static BOOL FindPage(HDESK desktop, DWORD pid, WINDOW_SEARCH *search)
{
    ZeroMemory(search, sizeof(*search));
    search->pid = pid;
    EnumDesktopWindows(desktop, FindSetupWindow, (LPARAM)search);
    return search->window && search->combo && search->page && search->title;
}
static BOOL ReadComboItem(HANDLE process, HWND combo, LRESULT index, WCHAR *text, SIZE_T capacity)
{
    DWORD_PTR result = 0;
    UNREFERENCED_PARAMETER(process);
    if (!SendMessageTimeoutW(combo, CB_GETLBTEXTLEN, (WPARAM)index, 0, SMTO_ABORTIFHUNG, 3000, &result) ||
        (LRESULT)result == CB_ERR || result >= capacity)
        return FALSE;
    // CB_GETLBTEXT is a system message below WM_USER: Windows marshals its
    // output into the caller's buffer even when the combo is in another process.
    if (!SendMessageTimeoutW(combo, CB_GETLBTEXT, (WPARAM)index, (LPARAM)text, SMTO_ABORTIFHUNG, 3000, &result) ||
        (LRESULT)result == CB_ERR)
        return FALSE;
    text[capacity - 1] = 0;
    return TRUE;
}
static BOOL CheckPageState(HMODULE dataModule, HANDLE process, WINDOW_SEARCH *page, SIZE_T localeIndex, BOOL checkAllNames)
{
    const LOCALE_ROW *locale = &Locales[localeIndex];
    DIALOG_INFO expected;
    HRSRC resource = FindResourceExW(dataModule, RT_DIALOG, MAKEINTRESOURCEW(IDD_WELCOME), locale->langId);
    if (!resource) return FALSE;
    HGLOBAL loaded = LoadResource(dataModule, resource);
    if (!loaded || !ParseWelcomeTemplate((const BYTE *)LockResource(loaded), SizeofResource(dataModule, resource), &expected)) return FALSE;
    LRESULT count = SendMessageW(page->combo, CB_GETCOUNT, 0, 0);
    LRESULT selected = SendMessageW(page->combo, CB_GETCURSEL, 0, 0);
    WCHAR title[256] = {0};
    GetWindowTextW(page->title, title, ARRAYSIZE(title));
    if (count != ARRAYSIZE(ExpectedLanguageNames) || selected != (LRESULT)localeIndex || wcscmp(title, expected.title) != 0) {
        fwprintf(stderr, L"%ls page mismatch: count=%Id selected=%Id title=%ls expected=%ls\n", locale->code, count, selected, title, expected.title);
        return FALSE;
    }
    LONG_PTR exStyle = GetWindowLongPtrW(page->page, GWL_EXSTYLE);
    BOOL rtl = (exStyle & (EXSTYLE_LAYOUTRTL | EXSTYLE_RTLREADING)) == (EXSTYLE_LAYOUTRTL | EXSTYLE_RTLREADING);
    if (rtl != locale->rtl) { fwprintf(stderr, L"%ls page RTL mismatch: exStyle=%08Ix\n", locale->code, exStyle); return FALSE; }
    if (checkAllNames) {
        for (LRESULT i = 0; i < count; i++) {
            WCHAR item[128] = {0};
            if (!ReadComboItem(process, page->combo, i, item, ARRAYSIZE(item)) || wcscmp(item, ExpectedLanguageNames[i]) != 0) {
                fwprintf(stderr, L"language item %Id mismatch: got=%ls expected=%ls\n", i, item, ExpectedLanguageNames[i]);
                return FALSE;
            }
        }
    }
    wprintf(L"%ls selected=%ls title=%ls combo=%Id rtl=%ls\n", locale->code, ExpectedLanguageNames[localeIndex], title, count, rtl ? L"yes" : L"no");
    return TRUE;
}
static BOOL SelectLanguage(HDESK desktop, DWORD pid, HANDLE process, HMODULE dataModule, WINDOW_SEARCH *page, SIZE_T localeIndex)
{
    HWND oldCombo = page->combo;
    DWORD_PTR result = 0;
    if (!SendMessageTimeoutW(page->combo, CB_SETCURSEL, localeIndex, 0, SMTO_ABORTIFHUNG, 3000, &result)) return FALSE;
    if (!SendMessageTimeoutW(page->page, WM_COMMAND, MAKEWPARAM(IDC_LANGUAGE, CBN_SELCHANGE), (LPARAM)page->combo, SMTO_ABORTIFHUNG, 3000, &result)) return FALSE;
    for (int i = 0; i < 100; i++) {
        WINDOW_SEARCH recreated;
        Sleep(100);
        if (FindPage(desktop, pid, &recreated) && recreated.combo != oldCombo &&
            CheckPageState(dataModule, process, &recreated, localeIndex, FALSE)) {
            *page = recreated;
            return TRUE;
        }
    }
    return FALSE;
}
static BOOL RunPrivateWelcome(const WCHAR *exePath)
{
    WCHAR desktopName[96], stationName[96], desktopPath[256], commandLine[1024];
    HWINSTA station = GetProcessWindowStation();
    DWORD needed = 0;
    if (!GetUserObjectInformationW(station, UOI_NAME, stationName, sizeof(stationName), &needed)) return FALSE;
    swprintf_s(desktopName, ARRAYSIZE(desktopName), L"CodexInstallerVerify_%lu", GetCurrentProcessId());
    swprintf_s(desktopPath, ARRAYSIZE(desktopPath), L"%ls\\%ls", stationName, desktopName);
    HDESK originalDesktop = GetThreadDesktop(GetCurrentThreadId());
    HDESK desktop = CreateDesktopW(desktopName, NULL, NULL, 0, DESKTOP_CREATEWINDOW | DESKTOP_ENUMERATE | DESKTOP_READOBJECTS | DESKTOP_WRITEOBJECTS, NULL);
    if (!desktop) { fwprintf(stderr, L"CreateDesktop failed: %lu\n", GetLastError()); return FALSE; }
    if (!SetThreadDesktop(desktop)) { fwprintf(stderr, L"SetThreadDesktop failed: %lu\n", GetLastError()); CloseDesktop(desktop); return FALSE; }
    swprintf_s(commandLine, ARRAYSIZE(commandLine), L"\"%ls\" -language en", exePath);
    STARTUPINFOW startup = {sizeof(startup)};
    startup.lpDesktop = desktopPath;
    PROCESS_INFORMATION child = {0};
    if (!CreateProcessW(exePath, commandLine, NULL, NULL, FALSE, CREATE_UNICODE_ENVIRONMENT, NULL, NULL, &startup, &child)) {
        fwprintf(stderr, L"CreateProcess failed: %lu\n", GetLastError()); SetThreadDesktop(originalDesktop); CloseDesktop(desktop); return FALSE;
    }
    HMODULE dataModule = LoadLibraryExW(exePath, NULL, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    WINDOW_SEARCH page = {0};
    BOOL ok = dataModule != NULL;
    for (int i = 0; ok && i < 120; i++) { if (FindPage(desktop, child.dwProcessId, &page)) break; Sleep(100); }
    if (!page.window) { fwprintf(stderr, L"Welcome wizard page/combo not found\n"); ok = FALSE; }
    HANDLE target = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, child.dwProcessId);
    if (!target) { fwprintf(stderr, L"OpenProcess failed: %lu\n", GetLastError()); ok = FALSE; }
    if (ok && !CheckPageState(dataModule, target, &page, 1, TRUE)) ok = FALSE; // en
    if (ok && !SelectLanguage(desktop, child.dwProcessId, target, dataModule, &page, 0)) { fwprintf(stderr, L"en->ja page recreation failed\n"); ok = FALSE; }
    if (ok && !SelectLanguage(desktop, child.dwProcessId, target, dataModule, &page, 12)) { fwprintf(stderr, L"ja->ar page recreation failed\n"); ok = FALSE; }
    if (ok && !SelectLanguage(desktop, child.dwProcessId, target, dataModule, &page, 1)) { fwprintf(stderr, L"ar->en page recreation failed\n"); ok = FALSE; }
    // Close only the welcome page; never activate Next, Finish, or install actions.
    if (page.window) SendMessageTimeoutW(page.window, WM_CLOSE, 0, 0, SMTO_ABORTIFHUNG, 3000, NULL);
    DWORD wait = WaitForSingleObject(child.hProcess, 8000);
    if (wait != WAIT_OBJECT_0) { fwprintf(stderr, L"Setup did not close with the welcome page; cleaning up owned process\n"); TerminateProcess(child.hProcess, 3); WaitForSingleObject(child.hProcess, 3000); ok = FALSE; }
    if (target) CloseHandle(target);
    if (dataModule) FreeLibrary(dataModule);
    CloseHandle(child.hThread); CloseHandle(child.hProcess);
    SetThreadDesktop(originalDesktop); CloseDesktop(desktop);
    return ok && wait == WAIT_OBJECT_0;
}

int wmain(int argc, WCHAR **argv)
{
    if (argc != 3) { fwprintf(stderr, L"usage: verify_installer --templates|--welcome <setup.exe>\n"); return 2; }
    if (wcscmp(argv[1], L"--templates") == 0) return InspectTemplates(argv[2]) ? 0 : 1;
    if (wcscmp(argv[1], L"--welcome") == 0) return RunPrivateWelcome(argv[2]) ? 0 : 1;
    return 2;
}
