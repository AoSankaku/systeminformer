/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 */

#ifndef _PH_LOCALIZATION_H
#define _PH_LOCALIZATION_H

#include <phbase.h>

// Mark a display-only literal in a constant initializer for catalog extraction.
// Its consumer still translates the text when presenting it to the user.
#define PH_UI_TEXT(Text) Text

EXTERN_C_START

typedef struct _PH_UI_LANGUAGE
{
    PCWSTR Code;
    PCWSTR Name;
    LANGID LanguageId;
    BOOLEAN RightToLeft;
} PH_UI_LANGUAGE, *PPH_UI_LANGUAGE;

PHLIBAPI
const PH_UI_LANGUAGE*
NTAPI
PhGetUILanguages(
    _Out_opt_ PULONG Count
    );

PHLIBAPI
PCWSTR
NTAPI
PhGetUILanguage(
    VOID
    );

PHLIBAPI
PCWSTR
NTAPI
PhGetDefaultUILanguage(
    VOID
    );

PHLIBAPI
LANGID
NTAPI
PhGetUILanguageId(
    VOID
    );

PHLIBAPI
BOOLEAN
NTAPI
PhIsUILanguageRTL(
    VOID
    );

PHLIBAPI
BOOLEAN
NTAPI
PhSetUILanguage(
    _In_opt_ HINSTANCE ResourceModule,
    _In_ PCWSTR Locale
    );

PHLIBAPI
PCWSTR
NTAPI
PhTranslate(
    _In_opt_ PCWSTR Text
    );

PHLIBAPI
PCWSTR
NTAPI
PhGetInstallUILanguage(
    _In_opt_ PCWSTR Directory
    );

PHLIBAPI
BOOLEAN
NTAPI
PhSaveInstallUILanguage(
    _In_opt_ PCWSTR Directory,
    _In_opt_ PCWSTR Locale
    );

EXTERN_C_END

#endif
