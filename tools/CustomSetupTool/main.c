/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     dmex
 *
 */

#include "setup.h"

#define SETUP_CMD_INSTALL    1
#define SETUP_CMD_UNINSTALL  2
#define SETUP_CMD_UPDATE     3
#define SETUP_CMD_SILENT     4
#define SETUP_CMD_UNATTENDED 5
#define SETUP_CMD_NOSTART    6
#define SETUP_CMD_HIDE       7
#define SETUP_CMD_LANGUAGE   8
#define SETUP_CMD_VALIDATE_LANGUAGE 9

BOOLEAN SetupSetLanguage(
    _Inout_ PPH_SETUP_CONTEXT Context,
    _In_ PCWSTR Locale,
    _In_ BOOLEAN Explicit
    )
{
    ULONG count;
    const PH_UI_LANGUAGE* languages = PhGetUILanguages(&count);

    for (ULONG i = 0; i < count; i++)
    {
        if (PhEqualStringZ(Locale, languages[i].Code, TRUE))
        {
            Context->SetupLanguage = languages[i].Code;
            Context->SetupLanguageExplicit = Explicit;
            return TRUE;
        }
    }

    return FALSE;
}

BOOLEAN SetupIsLanguageRightToLeft(
    VOID
    )
{
    return PhIsUILanguageRTL();
}

VOID SetupInitializeLanguage(
    _Inout_ PPH_SETUP_CONTEXT Context
    )
{
    PCWSTR locale;

    if (!Context->SetupLanguageExplicit)
    {
        locale = PhGetInstallUILanguage(PhGetString(Context->SetupInstallPath));
        if (!locale)
            locale = PhGetDefaultUILanguage();
        if (!SetupSetLanguage(Context, locale, FALSE))
            SetupSetLanguage(Context, L"en", FALSE);
    }

    PhSetUILanguage(PhInstanceHandle, Context->SetupLanguage);
}

PPH_STRING SetupGetLanguageCommandLine(
    _In_ PPH_SETUP_CONTEXT Context,
    _In_ PPH_STRINGREF CommandLine
    )
{
    PPH_STRING suffix;
    PPH_STRING commandLine;

    // The validated locale contains no quoting or command-line metacharacters.
    suffix = PhFormatString(L" -language %s", Context->SetupLanguage);
    commandLine = PhConcatStringRef2(CommandLine, &suffix->sr);
    PhDereferenceObject(suffix);
    return commandLine;
}

static ULONG SetupValidateLanguage(
    _In_ PPH_SETUP_CONTEXT Context
    )
{
    static const USHORT pageIds[] =
    {
        IDD_WELCOME, IDD_CONFIG, IDD_SHORTCUTS, IDD_UNINSTALL,
        IDD_INSTALL, IDD_COMPLETED, IDD_ERROR
    };
    PPH_STRING catalogName;
    BOOLEAN catalogExists;
    LANGID languageId;

    if (Context->SetupOperationSpecified)
        return ERROR_INVALID_PARAMETER;

    if (!PhSetUILanguage(PhInstanceHandle, Context->SetupValidationLanguage))
        return ERROR_RESOURCE_DATA_NOT_FOUND;

    languageId = PhGetUILanguageId();

    catalogName = PhConcatStrings2(L"PH_TRANSLATION_", Context->SetupValidationLanguage);
    for (PWSTR character = catalogName->Buffer; *character; character++)
    {
        if (*character == L'-')
            *character = L'_';
        else if (*character >= L'a' && *character <= L'z')
            *character -= L'a' - L'A';
    }
    catalogExists = FindResource(PhInstanceHandle, PhGetString(catalogName), RT_RCDATA) != NULL;
    PhDereferenceObject(catalogName);
    if (!catalogExists)
        return ERROR_RESOURCE_DATA_NOT_FOUND;

    // This source is present in the welcome dialog for every supported locale.
    // Checking its translation also detects a malformed/unloaded catalog that
    // would otherwise silently fall back to English.
    if (!PhEqualStringZ(Context->SetupValidationLanguage, L"en", FALSE) &&
        PhEqualStringZ(PhTranslate(L"Language:"), L"Language:", FALSE))
    {
        return ERROR_RESOURCE_DATA_NOT_FOUND;
    }

    for (ULONG i = 0; i < ARRAYSIZE(pageIds); i++)
    {
        if (!FindResourceEx(PhInstanceHandle, RT_DIALOG, MAKEINTRESOURCE(pageIds[i]), languageId))
            return ERROR_RESOURCE_DATA_NOT_FOUND;
    }

    return ERROR_SUCCESS;
}

/**
 * Subclass procedure for the setup task dialog.
 *
 * \param hwndDlg The task dialog window handle.
 * \param uMsg The window message.
 * \param wParam Additional message information.
 * \param lParam Additional message information.
 * \return The message result.
 */
LRESULT CALLBACK SetupTaskDialogSubclassProc(
    _In_ HWND hwndDlg,
    _In_ UINT uMsg,
    _In_ WPARAM wParam,
    _In_ LPARAM lParam
    )
{
    PPH_SETUP_CONTEXT context;
    WNDPROC oldWndProc;

    if (!(context = PhGetWindowContext(hwndDlg, UCHAR_MAX)))
        return 0;

    oldWndProc = context->TaskDialogWndProc;

    switch (uMsg)
    {
    case WM_DESTROY:
        {
            PhSetWindowContext(hwndDlg, UCHAR_MAX, oldWndProc);
            PhRemoveWindowContext(hwndDlg, UCHAR_MAX);
        }
        break;
    case SETUP_SHOWINSTALL:
        {
            ShowInstallPageDialog(context);
        }
        break;
    case SETUP_SHOWFINAL:
        {
            ShowCompletedPageDialog(context);
        }
        break;
    case SETUP_SHOWERROR:
        {
            ShowErrorPageDialog(context);
        }
        break;
    case SETUP_SHOWUNINSTALL:
        {
            ShowUninstallPageDialog(context);
        }
        break;
    case SETUP_SHOWUNINSTALLFINAL:
        {
            ShowUninstallCompletedPageDialog(context);
        }
        break;
    case SETUP_SHOWUNINSTALLERROR:
        {
            ShowUninstallErrorPageDialog(context);
        }
        break;

    case SETUP_SHOWUPDATE:
        {
            ShowUpdatePageDialog(context);
        }
        break;
    case SETUP_SHOWUPDATEFINAL:
        {
            ShowUpdateCompletedPageDialog(context);
        }
        break;
    case SETUP_SHOWUPDATEERROR:
        {
            ShowUpdateErrorPageDialog(context);
        }
        break;
    }

    return CallWindowProc(oldWndProc, hwndDlg, uMsg, wParam, lParam);
}

/**
 * Callback for initializing the setup task dialog.
 *
 * \param hwndDlg The task dialog window handle.
 * \param uMsg The notification message.
 * \param wParam Additional message information.
 * \param lParam Additional message information.
 * \param dwRefData The setup context.
 * \return S_OK to continue, otherwise an HRESULT value.
 */
HRESULT CALLBACK SetupTaskDialogBootstrapCallback(
    _In_ HWND hwndDlg,
    _In_ UINT uMsg,
    _In_ WPARAM wParam,
    _In_ LPARAM lParam,
    _In_ LONG_PTR dwRefData
    )
{
    PPH_SETUP_CONTEXT context = (PPH_SETUP_CONTEXT)dwRefData;

    switch (uMsg)
    {
    case TDN_CREATED:
        {
            LONG dpiValue;

            context->DialogHandle = hwndDlg;
            dpiValue = PhGetWindowDpi(hwndDlg);

            if (!context->IconLargeHandle)
            {
                context->IconLargeHandle = PhLoadIcon(
                    PhInstanceHandle,
                    MAKEINTRESOURCE(IDI_ICON),
                    PH_LOAD_ICON_SIZE_LARGE,
                    PhGetSystemMetrics(SM_CXICON, dpiValue),
                    PhGetSystemMetrics(SM_CYICON, dpiValue),
                    dpiValue
                    );
            }

            if (!context->IconSmallHandle)
            {
                context->IconSmallHandle = PhLoadIcon(
                    PhInstanceHandle,
                    MAKEINTRESOURCE(IDI_ICON),
                    PH_LOAD_ICON_SIZE_SMALL,
                    PhGetSystemMetrics(SM_CXSMICON, dpiValue),
                    PhGetSystemMetrics(SM_CYSMICON, dpiValue),
                    dpiValue
                    );
            }

            SendMessage(hwndDlg, WM_SETICON, ICON_SMALL, (LPARAM)context->IconSmallHandle);
            SendMessage(hwndDlg, WM_SETICON, ICON_BIG, (LPARAM)context->IconLargeHandle);

            context->TaskDialogWndProc = PhGetWindowProcedure(hwndDlg);
            PhSetWindowContext(hwndDlg, UCHAR_MAX, context);
            PhSetWindowProcedure(hwndDlg, SetupTaskDialogSubclassProc);

            SetupApplyDarkModeToPage(hwndDlg);

            switch (context->SetupMode)
            {
            default:
            case SetupCommandInstall:
                ShowWelcomePageDialog(context);
                break;
            case SetupCommandUninstall:
                ShowUninstallPageDialog(context);
                break;
            case SetupCommandUpdate:
                ShowUpdatePageDialog(context);
                break;
            }
        }
        break;
    }

    return S_OK;
}

/**
 * Shows the legacy Process Hacker version prompt.
 *
 * \return The task dialog result.
 */
LONG SetupShowMessagePromptForLegacyVersion(
    VOID
    )
{
    ULONG result;
    TASKDIALOG_BUTTON button = { IDOK, PhTranslate(L"OK") };
    TASKDIALOGCONFIG config = { sizeof(TASKDIALOGCONFIG) };

    config.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION;
    if (SetupIsLanguageRightToLeft())
        config.dwFlags |= TDF_RTL_LAYOUT;
    config.cButtons = 1;
    config.pButtons = &button;
    config.pszWindowTitle = PhTranslate(L"System Informer Setup");
    config.pszMainIcon = TD_INFORMATION_ICON;
    config.pszMainInstruction = PhTranslate(L"Hey there, before we continue...");
    config.pszContent =
        PhTranslate(L"- Process Hacker was renamed System Informer.\n"
        L"- Process Hacker does not support Windows 10 or 11.\n"
        L"- Process Hacker will not be updated.\n"
        L"- Process Hacker will not be uninstalled.\n\n"
        L"This update will now install System Informer.\n\nPlease remember to uninstall Process Hacker. Thanks <3");
    config.cxWidth = 200;

    //PhShowInformation2(
    //    NULL,
    //    L"Process Hacker",
    //    L"%s",
    //    L"Process Hacker was renamed System Informer.\n"
    //    L"The legacy version of Process Hacker is no longer maintained and will not receive updates.\r\n\r\n"
    //    L"The updater is now installing System Informer. The Process Hacker installation must be manually uninstalled"
    //    );

    if (PhShowTaskDialog(
        &config,
        &result,
        NULL,
        NULL
        ))
    {
        return result;
    }
    else
    {
        return INT_MAX;
    }
}

/**
 * Shows the task dialog setup UI.
 *
 * \param Context The setup context.
 */
VOID SetupShowDialog(
    _In_ PPH_SETUP_CONTEXT Context
    )
{
    PH_AUTO_POOL autoPool;
    BOOLEAN value = FALSE;
    TASKDIALOGCONFIG config;

    assert(!Context->Silent);

    PhInitializeAutoPool(&autoPool);

    if (Context->SetupIsLegacyUpdate)
    {
        SetupShowMessagePromptForLegacyVersion();
    }

    memset(&config, 0, sizeof(TASKDIALOGCONFIG));
    config.cbSize = sizeof(TASKDIALOGCONFIG);
    config.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_CAN_BE_MINIMIZED;
    if (SetupIsLanguageRightToLeft())
        config.dwFlags |= TDF_RTL_LAYOUT;
    config.hInstance = PhInstanceHandle;
    config.pszContent = PhTranslate(L"Initializing...");
    config.pfCallback = SetupTaskDialogBootstrapCallback;
    config.lpCallbackData = (LONG_PTR)Context;

    PhShowTaskDialog(&config, NULL, NULL, &value);

    if (value && Context->SetupCompleted && Context->SetupMode == SetupCommandInstall)
    {
        SetupExecuteApplication(Context);
    }

    PhDeleteAutoPool(&autoPool);
}

/**
 * Runs setup in silent mode.
 *
 * \param Context The setup context.
 */
VOID SetupSilent(
    _In_ PPH_SETUP_CONTEXT Context
    )
{
    NTSTATUS status;

    assert(Context->Silent);

    if (PhGetOwnTokenAttributes().Elevated)
    {
        BOOLEAN start;

        switch (Context->SetupMode)
        {
        default:
        case SetupCommandInstall:
            status = SetupProgressThread(Context);
            start = !Context->NoStart;
            break;
        case SetupCommandUninstall:
            status = SetupUninstallBuild(Context);
            start = FALSE;
            break;
        case SetupCommandUpdate:
            status = SetupUpdateBuild(Context);
            start = !Context->NoStart;
            break;
        }

        if (start && NT_SUCCESS(status) && NT_SUCCESS(Context->LastStatus))
        {
            SetupExecuteApplication(Context);
        }
    }
    else
    {
        PPH_STRING applicationFileName;
        PPH_STRING elevatedCommandLine;
        PH_STRINGREF applicationCommandLine;

        if (!NT_SUCCESS(status = PhGetProcessCommandLineStringRef(&applicationCommandLine)))
        {
            Context->LastStatus = status;
            return;
        }

        if (!(applicationFileName = PhGetApplicationFileNameWin32()))
        {
            Context->LastStatus = STATUS_NO_MEMORY;
            return;
        }

        elevatedCommandLine = SetupGetLanguageCommandLine(Context, &applicationCommandLine);
        status = PhShellExecuteEx(
            NULL,
            PhGetString(applicationFileName),
            PhGetString(elevatedCommandLine),
            NULL,
            SW_SHOW,
            PH_SHELL_EXECUTE_ADMIN,
            INFINITE,
            &Context->SubProcessHandle
            );
        PhDereferenceObject(elevatedCommandLine);
        PhDereferenceObject(applicationFileName);

        if (!NT_SUCCESS(status))
        {
            Context->LastStatus = status;
            return;
        }
    }

    Context->LastStatus = status;
}

/**
 * Parses the encoded KSystem Informer settings blob.
 *
 * \param KsiSettingsBlob The encoded settings blob.
 * \param Directory Receives the installation directory.
 * \param ServiceName Receives the service name.
 * \return TRUE if the settings blob was parsed, otherwise FALSE.
 */
_Success_(return)
BOOLEAN PhParseKsiSettingsBlob( // copied from ksisup.c (dmex)
    _In_ PPH_STRING KsiSettingsBlob,
    _Out_ PPH_STRING* Directory,
    _Out_ PPH_STRING* ServiceName
    )
{
    PPH_STRING directory = NULL;
    PPH_STRING serviceName = NULL;
    PSTR string;
    ULONG stringLength;
    PPH_BYTES value;
    PVOID object;

    stringLength = (ULONG)KsiSettingsBlob->Length / sizeof(WCHAR) / 2;
    string = PhAllocateZeroSafe(stringLength + sizeof(UNICODE_NULL));
    if (!string)
        return FALSE;

    if (PhHexStringToBufferEx(&KsiSettingsBlob->sr, stringLength, string))
    {
        value = PhCreateBytesEx(string, stringLength);

        if (NT_SUCCESS(PhCreateJsonParserEx(&object, value, FALSE)))
        {
            directory = PhGetJsonValueAsString(object, "KsiDirectory");
            serviceName = PhGetJsonValueAsString(object, "KsiServiceName");
            PhFreeJsonObject(object);
        }
        else
        {
            // legacy nightly
            directory = PhCreateStringEx((PWSTR)string, stringLength);
            serviceName = PhCreateString(L"KSystemInformer");

            if (!PhDoesDirectoryExistWin32(PhGetString(directory)))
            {
                PhClearReference(&directory);
                PhClearReference(&serviceName);
            }
        }

        PhDereferenceObject(value);
    }

    PhFree(string);

    if (!PhIsNullOrEmptyString(directory) &&
        !PhIsNullOrEmptyString(serviceName))
    {
        *Directory = directory;
        *ServiceName = serviceName;
        return TRUE;
    }

    PhClearReference(&serviceName);
    PhClearReference(&directory);
    return FALSE;
}

/**
 * Callback for parsing setup command line options.
 *
 * \param Option The command line option.
 * \param Value The command line option value.
 * \param Context The setup context.
 * \return TRUE to continue parsing, FALSE to stop.
 */
_Function_class_(PH_COMMAND_LINE_CALLBACK)
BOOLEAN NTAPI MainPropSheetCommandLineCallback(
    _In_opt_ PCPH_COMMAND_LINE_OPTION Option,
    _In_opt_ PPH_STRING Value,
    _In_ PVOID Context
    )
{
    PPH_SETUP_CONTEXT context = Context;

    if (Option)
    {
        if (Option->Id == SETUP_CMD_INSTALL || Option->Id == SETUP_CMD_UNINSTALL || Option->Id == SETUP_CMD_UPDATE)
            context->SetupOperationSpecified = TRUE;

        switch (Option->Id)
        {
        case SETUP_CMD_INSTALL:
            context->SetupMode = SetupCommandInstall;
            break;
        case SETUP_CMD_UNINSTALL:
            context->SetupMode = SetupCommandUninstall;
            break;
        case SETUP_CMD_UPDATE:
            context->SetupMode = SetupCommandUpdate;
            break;
        case SETUP_CMD_SILENT:
        case SETUP_CMD_UNATTENDED:
            context->Silent = TRUE;
            break;
        case SETUP_CMD_NOSTART:
            context->NoStart = TRUE;
            break;
        case SETUP_CMD_HIDE:
            context->Hide = TRUE;
            break;
        case SETUP_CMD_LANGUAGE:
            if (!Value || !SetupSetLanguage(context, PhGetString(Value), TRUE))
            {
                context->LastStatus = STATUS_INVALID_PARAMETER;
                return FALSE;
            }
            break;
        case SETUP_CMD_VALIDATE_LANGUAGE:
            if (!Value || !SetupSetLanguage(context, PhGetString(Value), TRUE))
            {
                context->LastStatus = STATUS_INVALID_PARAMETER;
                return FALSE;
            }
            context->SetupValidationLanguage = context->SetupLanguage;
            break;
        }

        if (Option->Id == SETUP_CMD_UPDATE && Value)
        {
            PPH_STRING directory;
            PPH_STRING serviceName;

            if (PhParseKsiSettingsBlob(Value, &directory, &serviceName))
            {
                PhSwapReference(&context->SetupInstallPath, directory);
                PhSwapReference(&context->SetupServiceName, serviceName);

                if (!PhEndsWithStringRef(&context->SetupInstallPath->sr, &PhNtPathSeparatorString, FALSE))
                {
                    PhMoveReference(&context->SetupInstallPath, PhConcatStringRef2(&directory->sr, &PhNtPathSeparatorString));
                }

            }
        }
    }

    return TRUE;
}

/**
 * Parses the setup command line.
 *
 * \param Context The setup context.
 */
VOID SetupParseCommandLine(
    _In_ PPH_SETUP_CONTEXT Context
    )
{
    static CONST PH_COMMAND_LINE_OPTION options[] =
    {
        { SETUP_CMD_INSTALL,   L"install",     NoArgumentType },
        { SETUP_CMD_UNINSTALL, L"uninstall",   NoArgumentType },
        { SETUP_CMD_UPDATE,    L"update",      OptionalArgumentType },
        //
        // Perform an "unattended" install/uninstall/update. This skips dialogs
        // and is implemented to support package managers (WinGet). Note that
        // "silent" is an alias for "unattended".
        //
        // TODO(jxy-s) Transition package manager manifests (WinGet) to use
        // "unattended" instead of "silent". This takes coordination with the
        // package manager repos and workflows. Both "silent" and "unattended"
        // will exist for a while until that transition is complete.
        //
        { SETUP_CMD_SILENT,     L"silent",     NoArgumentType },
        { SETUP_CMD_UNATTENDED, L"unattended", NoArgumentType },
        //
        // When performing an unattended install/update, the application is not
        // started when the setup completes. The default behavior starts the
        // application after the setup completes.
        //
        { SETUP_CMD_NOSTART,    L"nostart",    NoArgumentType },
        //
        // After the setup completes the application is started with "-hide".
        // See: PH_ARG_SHOWHIDDEN - This starts the application to the system
        // tray and does not show the main window.
        //
        { SETUP_CMD_HIDE,       L"hide",       NoArgumentType },
        // A pending optional argument invokes the callback with NULL at EOF,
        // allowing us to reject a missing locale as well as an unknown one.
        { SETUP_CMD_LANGUAGE,   L"language",   OptionalArgumentType },
        { SETUP_CMD_VALIDATE_LANGUAGE, L"validate-language", OptionalArgumentType },
    };
    PH_STRINGREF commandLine;

    if (NT_SUCCESS(PhGetProcessCommandLineStringRef(&commandLine)))
    {
        if (!PhParseCommandLine(
            &commandLine,
            options,
            ARRAYSIZE(options),
            PH_COMMAND_LINE_IGNORE_UNKNOWN_OPTIONS | PH_COMMAND_LINE_IGNORE_FIRST_PART,
            MainPropSheetCommandLineCallback,
            Context
            ))
        {
            Context->LastStatus = STATUS_INVALID_PARAMETER;
        }
    }
}

/**
 * Initializes the setup mutant.
 */
VOID SetupInitializeMutant(
    VOID
    )
{
    HANDLE mutantHandle;
    SIZE_T returnLength;
    PH_FORMAT format[2];
    WCHAR formatBuffer[0x100];

    PhInitFormatS(&format[0], L"SiSetupMutant_");
    PhInitFormatU(&format[1], HandleToUlong(NtCurrentProcessId()));

    if (PhFormatToBuffer(format, 2, formatBuffer, sizeof(formatBuffer), &returnLength))
    {
        PH_STRINGREF stringFormat;

        stringFormat.Buffer = formatBuffer;
        stringFormat.Length = returnLength - sizeof(UNICODE_NULL);

        PhCreateMutant(&mutantHandle, MUTANT_QUERY_STATE, PhGetNamespaceHandle2(), &stringFormat, TRUE);
    }
}

/**
 * Setup entry point.
 *
 * \param Instance The application instance handle.
 * \param PrevInstance The previous application instance handle.
 * \param CmdLine The command line.
 * \param CmdShow The window show command.
 * \return The process exit code.
 */
INT WINAPI wWinMain(
    _In_ HINSTANCE Instance,
    _In_opt_ HINSTANCE PrevInstance,
    _In_ PWSTR CmdLine,
    _In_ INT CmdShow
    )
{
    PPH_SETUP_CONTEXT context;

    if (!NT_SUCCESS(PhInitializePhLib(L"System Informer - Setup")))
        return EXIT_FAILURE;

    context = PhAllocateZeroSafe(sizeof(PH_SETUP_CONTEXT));
    if (!context) return EXIT_FAILURE;

    context->SetupCreateStartMenuShortcuts = TRUE;
    context->SetupCreateDesktopShortcut = TRUE;
    context->SetupStartMenuFolderName = PhReferenceEmptyString();

    SetupParseCommandLine(context);
    if (!NT_SUCCESS(context->LastStatus))
        return PhNtStatusToDosError(context->LastStatus);
    // The validation path has no windows, elevation, installation lookup,
    // registry/service operations, or persistent filesystem changes.
    if (context->SetupValidationLanguage)
        return SetupValidateLanguage(context);

    if (!HR_SUCCESS(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE)))
        return EXIT_FAILURE;
    SetupInitializeMutant();
    PhGuiSupportInitialization();
    PhConsoleSetForeground(NtCurrentProcess(), TRUE);

    if (!PhIsNullOrEmptyString(context->SetupInstallPath) && CheckApplicationInstallPathLegacy(context->SetupInstallPath))
    {
        PhMoveReference(&context->SetupInstallPath, SetupFindInstallDirectory());
        context->SetupIsLegacyUpdate = TRUE;
    }
    if (PhIsNullOrEmptyString(context->SetupInstallPath))
        context->SetupInstallPath = SetupFindInstallDirectory();

    SetupInitializeLanguage(context);
    SetupInitializeShortcutOptions(context);
    
    if (!context->Silent && context->SetupMode == SetupCommandUpdate && !PhGetOwnTokenAttributes().Elevated)
    {
        NTSTATUS status = STATUS_FAIL_CHECK;
        PPH_STRING applicationFileName;
        PH_STRINGREF applicationCommandLineStringRef;

        if (NT_SUCCESS(PhGetProcessCommandLineStringRef(&applicationCommandLineStringRef)))
        {
            if (applicationFileName = PhGetApplicationFileNameWin32())
            {
                PPH_STRING applicationCommandLine = SetupGetLanguageCommandLine(context, &applicationCommandLineStringRef);

                status = PhShellExecuteEx(
                    NULL,
                    PhGetString(applicationFileName),
                    PhGetString(applicationCommandLine),
                    NULL,
                    SW_SHOW,
                    PH_SHELL_EXECUTE_ADMIN,
                    0,
                    &context->SubProcessHandle
                    );

                PhDereferenceObject(applicationCommandLine);
                PhDereferenceObject(applicationFileName);
            }
        }

        if (!NT_SUCCESS(status))
        {
            context->LastStatus = status;
        }
    }
    else if (context->Silent)
    {
        SetupSilent(context);
    }
    else
    {
        SetupShowWizard(context);
    }

    if (context->SubProcessHandle)
    {
        PROCESS_BASIC_INFORMATION processInfo;

        PhWaitForSingleObject(context->SubProcessHandle, 0);
        PhGetProcessBasicInformation(context->SubProcessHandle, &processInfo);

        context->LastStatus = processInfo.ExitStatus;

        NtClose(context->SubProcessHandle);
    }

    PhExitApplication(context->LastStatus);
    return PhNtStatusToDosError(context->LastStatus);
}
