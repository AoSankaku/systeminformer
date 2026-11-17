/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 */

#include <ph.h>
#include <localization.h>
#include <mapldr.h>

#include <strsafe.h>

#define PH_TRANSLATION_MAGIC 0x314C4850 // "PHL1"
#define PH_TRANSLATION_VERSION 1
#define PH_TRANSLATION_HEADER_SIZE (sizeof(ULONG) * 4)
#define PH_TRANSLATION_MAX_FILE_SIZE 64

typedef struct _PH_TRANSLATION_ENTRY
{
    ULONG SourceOffset;
    ULONG TranslationOffset;
} PH_TRANSLATION_ENTRY, *PPH_TRANSLATION_ENTRY;

typedef struct _PH_TRANSLATION_STATE
{
    const PH_UI_LANGUAGE* Language;
    PCWSTR WindowsLocaleName;
    HINSTANCE ResourceModule;
    PCWSTR ResourceBuffer;
    ULONG ResourceLength;
    ULONG EntryCount;
    ULONG EntriesOffset;
} PH_TRANSLATION_STATE, *PPH_TRANSLATION_STATE;

static const PH_UI_LANGUAGE PhpUILanguages[] =
{
    { L"ja",     L"日本語",              0x0411, FALSE },
    { L"en",     L"English",             0x0409, FALSE },
    { L"zh-CN",  L"简体中文",             0x0804, FALSE },
    { L"zh-TW",  L"繁體中文（台灣）",     0x0404, FALSE },
    { L"zh-HK",  L"繁體中文（香港）",     0x0C04, FALSE },
    { L"hi",     L"हिन्दी",               0x0439, FALSE },
    { L"es",     L"Español",              0x0C0A, FALSE },
    { L"fr",     L"Français",             0x040C, FALSE },
    { L"de",     L"Deutsch",              0x0407, FALSE },
    { L"pt-BR",  L"Português (Brasil)",   0x0416, FALSE },
    { L"pt-PT",  L"Português (Portugal)", 0x0816, FALSE },
    { L"ru",     L"Русский",              0x0419, FALSE },
    { L"ar",     L"العربية",              0x0401, TRUE  },
    { L"id",     L"Bahasa Indonesia",     0x0421, FALSE },
    { L"ko",     L"한국어",                0x0412, FALSE },
    { L"vi",     L"Tiếng Việt",           0x042A, FALSE },
    { L"tr",     L"Türkçe",               0x041F, FALSE },
    { L"it",     L"Italiano",             0x0410, FALSE },
    { L"pl",     L"Polski",               0x0415, FALSE },
    { L"cs",     L"Čeština",              0x0405, FALSE },
    { L"ms",     L"Bahasa Melayu",        0x043E, FALSE },
    { L"ro",     L"Română",               0x0418, FALSE },
};

static const PCWSTR PhpWindowsLocaleNames[] =
{
    L"ja-JP", L"en-US", L"zh-CN", L"zh-TW", L"zh-HK", L"hi-IN",
    L"es-ES", L"fr-FR", L"de-DE", L"pt-BR", L"pt-PT", L"ru-RU",
    L"ar-SA", L"id-ID", L"ko-KR", L"vi-VN", L"tr-TR", L"it-IT",
    L"pl-PL", L"cs-CZ", L"ms-MY", L"ro-RO",
};

static PH_TRANSLATION_STATE PhpDefaultTranslationState =
{
    &PhpUILanguages[1],
    L"en-US",
    NULL,
    NULL,
    0,
    0,
    0
};

static PPH_TRANSLATION_STATE volatile PhpCurrentTranslationState = &PhpDefaultTranslationState;
static SRWLOCK PhpTranslationLock = SRWLOCK_INIT;

static const PH_UI_LANGUAGE* PhpFindUILanguageByCode(
    _In_opt_ PCWSTR Code
    )
{
    if (!Code)
        return NULL;

    for (ULONG i = 0; i < RTL_NUMBER_OF(PhpUILanguages); i++)
    {
        if (wcscmp(PhpUILanguages[i].Code, Code) == 0)
            return &PhpUILanguages[i];
    }

    return NULL;
}

static const PH_UI_LANGUAGE* PhpFindUILanguageById(
    _In_ LANGID LanguageId
    )
{
    for (ULONG i = 0; i < RTL_NUMBER_OF(PhpUILanguages); i++)
    {
        if (PhpUILanguages[i].LanguageId == LanguageId)
            return &PhpUILanguages[i];
    }

    for (ULONG i = 0; i < RTL_NUMBER_OF(PhpUILanguages); i++)
    {
        if (PRIMARYLANGID(PhpUILanguages[i].LanguageId) == PRIMARYLANGID(LanguageId))
            return &PhpUILanguages[i];
    }

    return NULL;
}

static PCWSTR PhpGetWindowsLocaleName(
    _In_ const PH_UI_LANGUAGE* Language
    )
{
    ULONG index = (ULONG)(Language - PhpUILanguages);

    if (index >= RTL_NUMBER_OF(PhpWindowsLocaleNames))
        return L"en-US";

    return PhpWindowsLocaleNames[index];
}

static const PH_UI_LANGUAGE* PhpFindUILanguageByLocaleName(
    _In_ PCWSTR LocaleName
    )
{
    LCID localeId;
    const PH_UI_LANGUAGE* language;

    localeId = LocaleNameToLCID(LocaleName, 0);
    if (!localeId)
        return NULL;

    language = PhpFindUILanguageById(LANGIDFROMLCID(localeId));
    if (language)
        return language;

    return NULL;
}

static BOOLEAN PhpGetCatalogString(
    _In_reads_bytes_(ResourceLength) PCWSTR ResourceBuffer,
    _In_ ULONG ResourceLength,
    _In_ ULONG Offset,
    _Out_ PCWSTR* String
    )
{
    ULONG characterCount;

    if ((Offset & (sizeof(WCHAR) - 1)) != 0 || Offset >= ResourceLength)
        return FALSE;

    characterCount = (ResourceLength - Offset) / sizeof(WCHAR);
    *String = ResourceBuffer + Offset / sizeof(WCHAR);

    for (ULONG i = 0; i < characterCount; i++)
    {
        if ((*String)[i] == UNICODE_NULL)
            return TRUE;
    }

    return FALSE;
}

static VOID PhpInitializeTranslationCatalog(
    _Inout_ PPH_TRANSLATION_STATE State
    )
{
    WCHAR resourceName[64];
    ULONG resourceLength;
    PVOID resourceBuffer;
    ULONG header[4];
    ULONG entriesLength;
    ULONG tableEnd;
    PCWSTR previousSource = NULL;

    if (!State->ResourceModule || State->Language == &PhpUILanguages[1])
        return;

    if (FAILED(StringCchPrintfW(
        resourceName,
        RTL_NUMBER_OF(resourceName),
        L"PH_TRANSLATION_%ls",
        State->Language->Code
        )))
    {
        return;
    }

    // RC named identifiers are uppercase and cannot contain a hyphen.
    for (PWSTR character = resourceName; *character; character++)
    {
        if (*character == L'-')
            *character = L'_';
        else if (*character >= L'a' && *character <= L'z')
            *character -= L'a' - L'A';
    }

    if (!NT_SUCCESS(PhLoadResource(
        State->ResourceModule,
        resourceName,
        RT_RCDATA,
        &resourceLength,
        &resourceBuffer
        )))
    {
        return;
    }

    if (resourceLength < PH_TRANSLATION_HEADER_SIZE)
        return;

    memcpy(header, resourceBuffer, sizeof(header));

    if (header[0] != PH_TRANSLATION_MAGIC ||
        header[1] != PH_TRANSLATION_VERSION ||
        header[3] != 0 ||
        header[2] > (resourceLength - PH_TRANSLATION_HEADER_SIZE) / sizeof(PH_TRANSLATION_ENTRY))
    {
        return;
    }

    entriesLength = header[2] * sizeof(PH_TRANSLATION_ENTRY);
    tableEnd = PH_TRANSLATION_HEADER_SIZE + entriesLength;

    for (ULONG i = 0; i < header[2]; i++)
    {
        PH_TRANSLATION_ENTRY entry;
        PCWSTR source;
        PCWSTR translation;

        memcpy(
            &entry,
            (PUCHAR)resourceBuffer + PH_TRANSLATION_HEADER_SIZE + i * sizeof(PH_TRANSLATION_ENTRY),
            sizeof(entry)
            );

        if (entry.SourceOffset < tableEnd || entry.TranslationOffset < tableEnd ||
            !PhpGetCatalogString(resourceBuffer, resourceLength, entry.SourceOffset, &source) ||
            !PhpGetCatalogString(resourceBuffer, resourceLength, entry.TranslationOffset, &translation) ||
            source[0] == UNICODE_NULL)
        {
            return;
        }

        UNREFERENCED_PARAMETER(translation);

        if (previousSource && wcscmp(previousSource, source) >= 0)
            return;

        previousSource = source;
    }

    State->ResourceBuffer = resourceBuffer;
    State->ResourceLength = resourceLength;
    State->EntryCount = header[2];
    State->EntriesOffset = PH_TRANSLATION_HEADER_SIZE;
}

const PH_UI_LANGUAGE* NTAPI PhGetUILanguages(
    _Out_opt_ PULONG Count
    )
{
    if (Count)
        *Count = RTL_NUMBER_OF(PhpUILanguages);

    return PhpUILanguages;
}

PCWSTR NTAPI PhGetUILanguage(
    VOID
    )
{
    PPH_TRANSLATION_STATE state;

    state = InterlockedCompareExchangePointer(
        (PVOID volatile*)&PhpCurrentTranslationState,
        NULL,
        NULL
        );

    return state->Language->Code;
}

PCWSTR NTAPI PhGetDefaultUILanguage(
    VOID
    )
{
    ULONG languageCount;
    ULONG languageCharacters = 0;
    PWSTR languageBuffer = NULL;
    const PH_UI_LANGUAGE* language = NULL;

    GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &languageCount, NULL, &languageCharacters);

    if (languageCharacters != 0 && languageCharacters <= 4096)
    {
        languageBuffer = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, languageCharacters * sizeof(WCHAR));

        if (languageBuffer && GetUserPreferredUILanguages(
            MUI_LANGUAGE_NAME,
            &languageCount,
            languageBuffer,
            &languageCharacters
            ))
        {
            PWSTR current = languageBuffer;
            PWSTR end = languageBuffer + languageCharacters;

            while (current < end && *current)
            {
                const PH_UI_LANGUAGE* candidate = PhpFindUILanguageByLocaleName(current);

                if (candidate)
                {
                    language = candidate;
                    break;
                }

                current += wcslen(current) + 1;
            }
        }

        if (languageBuffer)
            HeapFree(GetProcessHeap(), 0, languageBuffer);
    }

    if (!language)
        language = PhpFindUILanguageById(GetUserDefaultUILanguage());
    if (!language)
        language = PhpFindUILanguageById(GetSystemDefaultUILanguage());
    if (!language)
        language = &PhpUILanguages[1];

    return language->Code;
}

LANGID NTAPI PhGetUILanguageId(
    VOID
    )
{
    PPH_TRANSLATION_STATE state;

    state = InterlockedCompareExchangePointer(
        (PVOID volatile*)&PhpCurrentTranslationState,
        NULL,
        NULL
        );

    return state->Language->LanguageId;
}

BOOLEAN NTAPI PhIsUILanguageRTL(
    VOID
    )
{
    PPH_TRANSLATION_STATE state;

    state = InterlockedCompareExchangePointer(
        (PVOID volatile*)&PhpCurrentTranslationState,
        NULL,
        NULL
        );

    return state->Language->RightToLeft;
}

BOOLEAN NTAPI PhSetUILanguage(
    _In_opt_ HINSTANCE ResourceModule,
    _In_ PCWSTR Locale
    )
{
    const PH_UI_LANGUAGE* language;
    PPH_TRANSLATION_STATE state;
    PPH_TRANSLATION_STATE current;
    WCHAR preferredLanguages[LOCALE_NAME_MAX_LENGTH + 1] = { 0 };
    ULONG languageCount;

    if (!(language = PhpFindUILanguageByCode(Locale)))
        return FALSE;

    AcquireSRWLockExclusive(&PhpTranslationLock);

    current = InterlockedCompareExchangePointer(
        (PVOID volatile*)&PhpCurrentTranslationState,
        NULL,
        NULL
        );

    if (current->Language == language && current->ResourceModule == ResourceModule)
    {
        ReleaseSRWLockExclusive(&PhpTranslationLock);
        return TRUE;
    }

    state = PhAllocateZero(sizeof(PH_TRANSLATION_STATE));
    state->Language = language;
    state->WindowsLocaleName = PhpGetWindowsLocaleName(language);
    state->ResourceModule = ResourceModule;
    PhpInitializeTranslationCatalog(state);

    StringCchCopyW(preferredLanguages, RTL_NUMBER_OF(preferredLanguages), state->WindowsLocaleName);
    languageCount = 0;
    SetProcessPreferredUILanguages(MUI_LANGUAGE_NAME, preferredLanguages, &languageCount);
    SetThreadPreferredUILanguages(MUI_LANGUAGE_NAME, preferredLanguages, &languageCount);

    // State and resource pointers are kept for process lifetime so readers that
    // started before a language switch never observe freed catalog memory.
    InterlockedExchangePointer((PVOID volatile*)&PhpCurrentTranslationState, state);

    ReleaseSRWLockExclusive(&PhpTranslationLock);
    return TRUE;
}

PCWSTR NTAPI PhTranslate(
    _In_opt_ PCWSTR Text
    )
{
    PPH_TRANSLATION_STATE state;
    ULONG low;
    ULONG high;

    if (IS_INTRESOURCE(Text))
        return Text;

    state = InterlockedCompareExchangePointer(
        (PVOID volatile*)&PhpCurrentTranslationState,
        NULL,
        NULL
        );

    if (!state->ResourceBuffer || state->EntryCount == 0)
        return Text;

    low = 0;
    high = state->EntryCount;

    while (low < high)
    {
        ULONG middle = low + (high - low) / 2;
        PH_TRANSLATION_ENTRY entry;
        PCWSTR source;
        PCWSTR translation;
        LONG compare;

        memcpy(
            &entry,
            (PUCHAR)state->ResourceBuffer + state->EntriesOffset + middle * sizeof(PH_TRANSLATION_ENTRY),
            sizeof(entry)
            );

        if (!PhpGetCatalogString(state->ResourceBuffer, state->ResourceLength, entry.SourceOffset, &source) ||
            !PhpGetCatalogString(state->ResourceBuffer, state->ResourceLength, entry.TranslationOffset, &translation))
        {
            return Text;
        }

        compare = wcscmp(Text, source);

        if (compare == 0)
            return translation;
        else if (compare < 0)
            high = middle;
        else
            low = middle + 1;
    }

    return Text;
}

static PPH_STRING PhpGetInstallLanguagePath(
    _In_opt_ PCWSTR Directory
    )
{
    SIZE_T length;

    if (!Directory || !(length = wcslen(Directory)) || length > 32760)
        return NULL;

    if (Directory[length - 1] == L'\\' || Directory[length - 1] == L'/')
        return PhConcatStrings(2, Directory, L"language.txt");
    else
        return PhConcatStrings(3, Directory, L"\\", L"language.txt");
}

PCWSTR NTAPI PhGetInstallUILanguage(
    _In_opt_ PCWSTR Directory
    )
{
    PPH_STRING path;
    HANDLE fileHandle;
    FILE_ATTRIBUTE_TAG_INFO attributeInfo;
    CHAR bytes[PH_TRANSLATION_MAX_FILE_SIZE];
    ULONG totalBytes = 0;
    ULONG bytesRead;
    BOOLEAN readSuccess = TRUE;
    PCWSTR result = NULL;

    if (!(path = PhpGetInstallLanguagePath(Directory)))
        return NULL;

    fileHandle = CreateFileW(
        path->Buffer,
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        NULL,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT,
        NULL
        );
    PhDereferenceObject(path);

    if (fileHandle == INVALID_HANDLE_VALUE)
        return NULL;

    if (GetFileType(fileHandle) != FILE_TYPE_DISK ||
        !GetFileInformationByHandleEx(fileHandle, FileAttributeTagInfo, &attributeInfo, sizeof(attributeInfo)) ||
        (attributeInfo.FileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
    {
        CloseHandle(fileHandle);
        return NULL;
    }

    while (totalBytes < sizeof(bytes))
    {
        NTSTATUS status = PhReadFile(fileHandle, bytes + totalBytes, sizeof(bytes) - totalBytes, NULL, &bytesRead);

        if (status == STATUS_END_OF_FILE)
            break;
        if (!NT_SUCCESS(status))
        {
            readSuccess = FALSE;
            break;
        }
        if (bytesRead == 0)
            break;

        totalBytes += bytesRead;
    }

    CloseHandle(fileHandle);

    if (!readSuccess || totalBytes == 0 || totalBytes >= sizeof(bytes))
        return NULL;

    if (bytes[totalBytes - 1] == '\n')
    {
        totalBytes--;

        if (totalBytes && bytes[totalBytes - 1] == '\r')
            totalBytes--;
    }

    if (totalBytes == 0)
        return NULL;

    for (ULONG i = 0; i < totalBytes; i++)
    {
        if (bytes[i] == '\r' || bytes[i] == '\n' || (UCHAR)bytes[i] > 0x7F)
            return NULL;
    }

    for (ULONG i = 0; i < RTL_NUMBER_OF(PhpUILanguages); i++)
    {
        SIZE_T codeLength = wcslen(PhpUILanguages[i].Code);

        if (codeLength != totalBytes)
            continue;

        BOOLEAN equal = TRUE;

        for (ULONG j = 0; j < totalBytes; j++)
        {
            if ((UCHAR)bytes[j] != (UCHAR)PhpUILanguages[i].Code[j])
            {
                equal = FALSE;
                break;
            }
        }

        if (equal)
        {
            result = PhpUILanguages[i].Code;
            break;
        }
    }

    return result;
}

BOOLEAN NTAPI PhSaveInstallUILanguage(
    _In_opt_ PCWSTR Directory,
    _In_opt_ PCWSTR Locale
    )
{
    const PH_UI_LANGUAGE* language;
    PPH_STRING path;
    PPH_STRING temporaryPath = NULL;
    HANDLE fileHandle = INVALID_HANDLE_VALUE;
    WCHAR suffix[64];
    CHAR contents[8];
    SIZE_T codeLength;
    ULONG bytesWritten;
    BOOLEAN success = FALSE;
    BOOLEAN temporaryCreated = FALSE;

    if (!(language = PhpFindUILanguageByCode(Locale)) || !(path = PhpGetInstallLanguagePath(Directory)))
        return FALSE;

    codeLength = wcslen(language->Code);

    for (ULONG attempt = 0; attempt < 8; attempt++)
    {
        HRESULT hr = StringCchPrintfW(
            suffix,
            RTL_NUMBER_OF(suffix),
            L".tmp-%08lx-%08lx-%08lx",
            GetCurrentProcessId(),
            GetCurrentThreadId(),
            GetTickCount() + attempt
            );

        if (FAILED(hr))
            break;

        temporaryPath = PhConcatStrings(2, path->Buffer, suffix);

        fileHandle = CreateFileW(
            temporaryPath->Buffer,
            GENERIC_WRITE,
            0,
            NULL,
            CREATE_NEW,
            FILE_ATTRIBUTE_NORMAL,
            NULL
            );

        if (fileHandle != INVALID_HANDLE_VALUE)
        {
            temporaryCreated = TRUE;
            break;
        }

        ULONG error = GetLastError();
        PhDereferenceObject(temporaryPath);
        temporaryPath = NULL;

        if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS)
            break;
    }

    if (fileHandle == INVALID_HANDLE_VALUE)
        goto Cleanup;

    for (SIZE_T i = 0; i < codeLength; i++)
        contents[i] = (CHAR)language->Code[i];
    contents[codeLength] = '\n';

    if (!WriteFile(fileHandle, contents, (ULONG)codeLength + 1, &bytesWritten, NULL) ||
        bytesWritten != codeLength + 1 ||
        !FlushFileBuffers(fileHandle))
    {
        goto Cleanup;
    }

    if (!CloseHandle(fileHandle))
    {
        fileHandle = INVALID_HANDLE_VALUE;
        goto Cleanup;
    }
    fileHandle = INVALID_HANDLE_VALUE;

    success = !!MoveFileExW(
        temporaryPath->Buffer,
        path->Buffer,
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH
        );
    if (success)
        temporaryCreated = FALSE;

Cleanup:
    if (fileHandle != INVALID_HANDLE_VALUE)
        CloseHandle(fileHandle);
    if (temporaryCreated && temporaryPath)
        DeleteFileW(temporaryPath->Buffer);
    if (temporaryPath)
        PhDereferenceObject(temporaryPath);
    PhDereferenceObject(path);

    return success;
}
