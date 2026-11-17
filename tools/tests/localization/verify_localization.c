/* Headless checks of production locale lookup, resources and install defaults.
 * The only writes are language.txt and its atomic temporary files in argv[1],
 * which must be an empty task-owned temporary directory.
 */
#include <ph.h>
#include <guisup.h>
#include <mapldr.h>
#include "../../../SystemInformer/resource.h"
#include <assert.h>
#include <crtdbg.h>
#include <stdio.h>
#include <shellapi.h>

static BOOL ContainsText(PVOID resource, ULONG length, PCWSTR text)
{
    SIZE_T bytes = (wcslen(text) + 1) * sizeof(WCHAR);
    if (bytes > length)
        return FALSE;
    for (ULONG offset = 0; offset <= length - bytes; offset += sizeof(WCHAR))
    {
        if (memcmp((PUCHAR)resource + offset, text, bytes) == 0)
            return TRUE;
    }
    return FALSE;
}

static BOOL WriteFixture(PCWSTR path, const char* content, DWORD length)
{
    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD written;
    if (file == INVALID_HANDLE_VALUE)
        return FALSE;
    BOOL result = WriteFile(file, content, length, &written, NULL) && written == length;
    CloseHandle(file);
    return result;
}

int wmain(int argc, wchar_t** argv)
{
    ULONG count;
    HINSTANCE module = GetModuleHandleW(NULL);
    const PH_UI_LANGUAGE* languages;
    PCWSTR originalJapanese = NULL;
    PPH_STRING languagePath;
    PPH_STRING temporaryPattern;
    WIN32_FIND_DATAW found;
    HANDLE search;
    const PCWSTR unchanged[] = {
        L"C:\\sample\\Name.exe", L"SiMutant_", L"SiViewerMutant_",
        L"SystemInformer_", L"Unknown non-UI value 70219"
    };

    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    // Initialize before invoking delay-loaded Shell32 or CRT diagnostics.
    NTSTATUS status = PhInitializePhLib(L"Localization verification");
    if (!NT_SUCCESS(status))
        return 2;
    _set_error_mode(_OUT_TO_STDERR);
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);

    // phlib deliberately stubs GetCommandLineW; read the real PEB command line.
    argv = CommandLineToArgvW(NtCurrentPeb()->ProcessParameters->CommandLine.Buffer, &argc);

    if (!argv || argc != 2)
    {
        fprintf(stderr, "Expected a task-owned temporary directory (argc=%d)\n", argc);
        fwprintf(stderr, L"Command line: %s\n", NtCurrentPeb()->ProcessParameters->CommandLine.Buffer);
        return 2;
    }
    languages = PhGetUILanguages(&count);
    fputs("CHECK: locale catalogs and resource selection\n", stderr);
    assert(count == 22);
    assert(PhGetDefaultUILanguage() && *PhGetDefaultUILanguage());
    assert(!PhSetUILanguage(module, L"../not-a-language"));
    assert(!PhSetUILanguage(module, L""));

    for (ULONG i = 0; i < count; i++)
    {
        fwprintf(stderr, L"CHECK: %s\n", languages[i].Code);
        assert(languages[i].Name && *languages[i].Name);
        for (ULONG previous = 0; previous < i; previous++)
            assert(wcscmp(languages[previous].Code, languages[i].Code) != 0);
        assert(PhSetUILanguage(module, languages[i].Code));
        assert(wcscmp(PhGetUILanguage(), languages[i].Code) == 0);
        assert(PhGetUILanguageId() == languages[i].LanguageId);
        assert(!!PhIsUILanguageRTL() == !!languages[i].RightToLeft);
        if (wcscmp(languages[i].Code, L"en") != 0)
        {
            PVOID resource;
            ULONG length;
            assert(wcscmp(PhTranslate(L"Language:"), L"Language:") != 0);
            assert(NT_SUCCESS(PhLoadResource(module, MAKEINTRESOURCEW(IDD_OPTGENERAL), RT_DIALOG, &length, &resource)));
            assert(ContainsText(resource, length, PhTranslate(L"Language:")));
            assert(length >= sizeof(DLGTEMPLATEEX));
            PDLGTEMPLATEEX dialog = resource;
            assert(dialog->signature == 0xffff);
            assert(!!(dialog->exStyle & WS_EX_LAYOUTRTL) == !!languages[i].RightToLeft);
        }
        else
        {
            assert(wcscmp(PhTranslate(L"Language:"), L"Language:") == 0);
        }
        if (wcscmp(languages[i].Code, L"ja") == 0)
            originalJapanese = PhTranslate(L"Language:");
        for (ULONG value = 0; value < RTL_NUMBER_OF(unchanged); value++)
            assert(wcscmp(PhTranslate(unchanged[value]), unchanged[value]) == 0);
    }
    assert(originalJapanese && wcscmp(originalJapanese, L"Language:") != 0);
    assert(PhTranslate(NULL) == NULL);
    assert(PhTranslate(MAKEINTRESOURCEW(101)) == MAKEINTRESOURCEW(101));

    fputs("CHECK: installation defaults\n", stderr);
    languagePath = PhConcatStrings(2, argv[1], L"\\language.txt");
    assert(GetFileAttributesW(languagePath->Buffer) == INVALID_FILE_ATTRIBUTES);
    assert(PhGetInstallUILanguage(argv[1]) == NULL);
    for (ULONG i = 0; i < count; i++)
    {
        assert(PhSaveInstallUILanguage(argv[1], languages[i].Code));
        PCWSTR restored = PhGetInstallUILanguage(argv[1]);
        assert(restored && wcscmp(restored, languages[i].Code) == 0);
    }
    assert(!PhSaveInstallUILanguage(argv[1], L"unsupported"));
    assert(wcscmp(PhGetInstallUILanguage(argv[1]), languages[count - 1].Code) == 0);
    assert(WriteFixture(languagePath->Buffer, "ja\nextra", 8));
    assert(PhGetInstallUILanguage(argv[1]) == NULL);
    assert(WriteFixture(languagePath->Buffer, "ja\0tr", 5));
    assert(PhGetInstallUILanguage(argv[1]) == NULL);
    assert(WriteFixture(languagePath->Buffer, "zz\n", 3));
    assert(PhGetInstallUILanguage(argv[1]) == NULL);
    CHAR oversized[128];
    memset(oversized, 'a', sizeof(oversized));
    assert(WriteFixture(languagePath->Buffer, oversized, sizeof(oversized)));
    assert(PhGetInstallUILanguage(argv[1]) == NULL);
    assert(PhSaveInstallUILanguage(argv[1], L"ja"));
    assert(wcscmp(PhGetInstallUILanguage(argv[1]), L"ja") == 0);
    temporaryPattern = PhConcatStrings(2, languagePath->Buffer, L".tmp-*");
    search = FindFirstFileW(temporaryPattern->Buffer, &found);
    assert(search == INVALID_HANDLE_VALUE);
    assert(DeleteFileW(languagePath->Buffer));
    PhDereferenceObject(temporaryPattern);
    PhDereferenceObject(languagePath);
    LocalFree(argv);
    puts("PASS: 22 locale catalogs, localized dialog selection/RTL, stable data, lifetime and atomic installation defaults");
    return 0;
}
