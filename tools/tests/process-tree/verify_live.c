/* Non-visible checks of a task-owned System Informer instance. Preferred usage:
 * verify_live.exe --launch-hidden <EXE> <fixture-settings> <mode>
 * Modes: --memory, --columns-set/check, --migrate-seed/check/hide/hidden-check,
 * and --tabs. The launcher creates
 * a private desktop, never displays it, and terminates only its own instance.
 * Direct <PID> [mode] attachment is also available for controlled test instances.
 * No service/process controls or working-set limits are changed.
 */
#include <phapp.h>
#include <proctree.h>
#include <procprv.h>
#include <mainwnd.h>
#include <psapi.h>
#include "../../../SystemInformer/resource.h"
#include <stdio.h>

#pragma comment(lib, "psapi.lib")

static DWORD TargetPid;
static HWND MainWindow;
static HWND ProcessTree;
static HANDLE Target;

static BOOL CALLBACK FindTree(HWND window, LPARAM parameter)
{
    WCHAR name[80];
    UNREFERENCED_PARAMETER(parameter);

    GetClassNameW(window, name, RTL_NUMBER_OF(name));
    if (wcscmp(name, PH_TREENEW_CLASSNAME) == 0 &&
        (GetWindowLongPtrW(window, GWL_STYLE) & WS_VISIBLE))
    {
        ProcessTree = window;
        return FALSE;
    }
    return TRUE;
}

static BOOL CALLBACK FindMain(HWND window, LPARAM parameter)
{
    DWORD pid;
    UNREFERENCED_PARAMETER(parameter);

    GetWindowThreadProcessId(window, &pid);
    if (pid == TargetPid)
    {
        EnumChildWindows(window, FindTree, 0);
        if (ProcessTree)
        {
            MainWindow = window;
            return FALSE;
        }
    }
    return TRUE;
}

static BOOL ReadRemote(PVOID address, PVOID buffer, SIZE_T size)
{
    SIZE_T length;
    return ReadProcessMemory(Target, address, buffer, size, &length) && length == size;
}

static BOOL ReadColumn(ULONG id, PPH_TREENEW_COLUMN column)
{
    PVOID remote = VirtualAllocEx(Target, NULL, sizeof(*column), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    BOOL result;

    if (!remote)
        return FALSE;
    result = SendMessageW(ProcessTree, TNM_GETCOLUMN, id, (LPARAM)remote) &&
        ReadRemote(remote, column, sizeof(*column));
    VirtualFreeEx(Target, remote, 0, MEM_RELEASE);
    return result;
}

static BOOL ReadHeader(ULONG id, PWSTR text, SIZE_T capacity)
{
    PH_TREENEW_COLUMN column;
    HDITEMW item = {0};
    HWND header = (HWND)SendMessageW(ProcessTree, TNM_GETHEADER, 0, 0);
    SIZE_T bytes = sizeof(item) + capacity * sizeof(WCHAR), written;
    PVOID remote;
    BOOL result;

    if (!header || !ReadColumn(id, &column))
        return FALSE;
    remote = VirtualAllocEx(Target, NULL, bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!remote)
        return FALSE;
    item.mask = HDI_TEXT;
    item.pszText = (PWSTR)((PBYTE)remote + sizeof(item));
    item.cchTextMax = (INT)capacity;
    result = WriteProcessMemory(Target, remote, &item, sizeof(item), &written) &&
        written == sizeof(item) &&
        SendMessageW(header, HDM_GETITEMW, column.s.ViewIndex, (LPARAM)remote) &&
        ReadRemote(item.pszText, text, capacity * sizeof(WCHAR));
    VirtualFreeEx(Target, remote, 0, MEM_RELEASE);
    if (result)
        text[capacity - 1] = UNICODE_NULL;
    return result;
}

static BOOL SetColumnVisible(ULONG id, BOOLEAN visible)
{
    PH_TREENEW_COLUMN column = {0};
    PVOID remote = VirtualAllocEx(Target, NULL, sizeof(column), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    BOOL result;
    SIZE_T written;

    if (!remote)
        return FALSE;
    column.Id = id;
    column.Visible = visible;
    result = WriteProcessMemory(Target, remote, &column, sizeof(column), &written) &&
        written == sizeof(column) &&
        SendMessageW(ProcessTree, TNM_SETCOLUMN, TN_COLUMN_FLAG_VISIBLE, (LPARAM)remote);
    VirtualFreeEx(Target, remote, 0, MEM_RELEASE);
    return result;
}

static BOOL SetColumnWidth(ULONG id, LONG width)
{
    PH_TREENEW_COLUMN column = {0};
    SIZE_T written;
    PVOID remote = VirtualAllocEx(Target, NULL, sizeof(column), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    BOOL result;

    if (!remote)
        return FALSE;
    column.Id = id;
    column.Width = width;
    result = WriteProcessMemory(Target, remote, &column, sizeof(column), &written) &&
        written == sizeof(column) && SendMessageW(ProcessTree, TNM_SETCOLUMN, TN_COLUMN_WIDTH, (LPARAM)remote);
    VirtualFreeEx(Target, remote, 0, MEM_RELEASE);
    return result;
}

static BOOL SetColumnOrder(const ULONG *order, ULONG count)
{
    SIZE_T bytes = count * sizeof(ULONG), written;
    PVOID remote = VirtualAllocEx(Target, NULL, bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    BOOL result;

    if (!remote)
        return FALSE;
    result = WriteProcessMemory(Target, remote, order, bytes, &written) && written == bytes &&
        SendMessageW(ProcessTree, TNM_SETCOLUMNORDERARRAY, count, (LPARAM)remote);
    VirtualFreeEx(Target, remote, 0, MEM_RELEASE);
    return result;
}

static BOOL CheckMigration(PCWSTR mode)
{
    BOOL seed = wcscmp(mode, L"--migrate-seed") == 0;
    BOOL hide = wcscmp(mode, L"--migrate-hide") == 0;
    BOOL hidden = seed || hide || wcscmp(mode, L"--migrate-hidden-check") == 0;
    ULONG plugin = ULONG_MAX, count = 0, order[10];
    ULONG maxId = (ULONG)SendMessageW(ProcessTree, TNM_GETMAXID, 0, 0);
    PH_TREENEW_COLUMN column;
    DWORD_PTR reply;
    BOOL fixedName;

    for (ULONG id = PHPRTLC_MAXIMUM; id <= min(maxId, PHPRTLC_MAXIMUM + 512); id++)
    {
        if (ReadColumn(id, &column))
        {
            plugin = id;
            break;
        }
    }
    if (plugin == ULONG_MAX || !ReadColumn(PHPRTLC_NAME, &column))
        return FALSE;
    fixedName = column.Fixed && column.Visible;
    if (!column.Fixed && column.Visible)
        order[count++] = PHPRTLC_NAME;
    order[count++] = PHPRTLC_CPU;
    order[count++] = PHPRTLC_DESCRIPTION;
    order[count++] = plugin;
    if (!hidden)
        order[count++] = PHPRTLC_WORKINGSET;
    order[count++] = PHPRTLC_PRIVATEBYTES;
    order[count++] = PHPRTLC_PID;
    order[count++] = PHPRTLC_IOTOTALRATE;

    if (seed || hide)
    {
        if (!SetColumnVisible(PHPRTLC_WORKINGSET, FALSE) ||
            !SetColumnVisible(PHPRTLC_PRIVATEBYTES, TRUE) ||
            !SetColumnVisible(PHPRTLC_USERNAME, FALSE) || !SetColumnVisible(PHPRTLC_PRIVATEWS, FALSE) ||
            !SetColumnVisible(plugin, TRUE) || !SetColumnWidth(PHPRTLC_PID, 93) ||
            !SetColumnWidth(PHPRTLC_PRIVATEBYTES, 137) || !SetColumnOrder(order, count))
            return FALSE;
        SendMessageW(ProcessTree, TNM_SETSORT, PHPRTLC_PRIVATEBYTES, DescendingSortOrder);
        if (!SendMessageTimeoutW(MainWindow, WM_PH_SAVE_ALL_SETTINGS, 0, 0,
            SMTO_ABORTIFHUNG, 10000, &reply))
            return FALSE;
    }

    for (ULONG i = 0; i < count; i++)
    {
        if (!ReadColumn(order[i], &column) || !column.Visible || column.DisplayIndex != i)
        {
            fprintf(stderr, "Migration changed column %lu order/visibility at %lu\n", order[i], i);
            return FALSE;
        }
    }
    if (!ReadColumn(PHPRTLC_WORKINGSET, &column) || column.Visible == hidden ||
        !ReadColumn(PHPRTLC_USERNAME, &column) || column.Visible ||
        !ReadColumn(PHPRTLC_PRIVATEWS, &column) || column.Visible ||
        !ReadColumn(PHPRTLC_PID, &column) || column.Width != 93 ||
        !ReadColumn(PHPRTLC_PRIVATEBYTES, &column) || column.Width != 137)
        return FALSE;
    if ((ULONG)SendMessageW(ProcessTree, TNM_GETVISIBLECOLUMNCOUNT, 0, 0) != count + (fixedName ? 1 : 0))
        return FALSE;

    ULONG sort[2];
    PVOID remote = VirtualAllocEx(Target, NULL, sizeof(sort), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!remote)
        return FALSE;
    BOOL result = SendMessageW(ProcessTree, TNM_GETSORT, (WPARAM)remote, (LPARAM)((PULONG)remote + 1)) &&
        ReadRemote(remote, sort, sizeof(sort));
    VirtualFreeEx(Target, remote, 0, MEM_RELEASE);
    if (!result || sort[0] != PHPRTLC_PRIVATEBYTES || sort[1] != DescendingSortOrder)
        return FALSE;
    puts(seed ? "PASS: legacy fixture saved with hidden RAM and custom/plugin columns" :
        hide ? "PASS: user can hide RAM after migration" :
        hidden ? "PASS: hidden RAM preference survived restart without reapplying migration" :
        "PASS: RAM migrated beside commit; other column order/widths/plugin/sort preserved");
    return TRUE;
}

static BOOL CheckColumns(BOOL apply)
{
    // Same visibility/order APIs used by the existing column editor. Fixture only.
    const ULONG order[] = {PHPRTLC_WORKINGSET, PHPRTLC_PRIVATEWS, PHPRTLC_PRIVATEBYTES,
        PHPRTLC_CPU, PHPRTLC_PID, PHPRTLC_IOTOTALRATE, PHPRTLC_DESCRIPTION};
    PH_TREENEW_COLUMN column;

    if (apply)
    {
        PVOID remote;
        SIZE_T written;
        DWORD_PTR reply;

        if (!ReadColumn(PHPRTLC_WORKINGSET, &column) || !column.Visible)
        {
            fputs("Fresh layout did not show the RAM working-set column\n", stderr);
            return FALSE;
        }
        if (!SetColumnVisible(PHPRTLC_WORKINGSET, TRUE) ||
            !SetColumnVisible(PHPRTLC_PRIVATEWS, TRUE) ||
            !SetColumnVisible(PHPRTLC_USERNAME, FALSE))
            return FALSE;
        remote = VirtualAllocEx(Target, NULL, sizeof(order), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (!remote)
            return FALSE;
        BOOL result = WriteProcessMemory(Target, remote, order, sizeof(order), &written) &&
            written == sizeof(order) &&
            SendMessageW(ProcessTree, TNM_SETCOLUMNORDERARRAY, RTL_NUMBER_OF(order), (LPARAM)remote);
        VirtualFreeEx(Target, remote, 0, MEM_RELEASE);
        if (!result || !SendMessageTimeoutW(MainWindow, WM_PH_SAVE_ALL_SETTINGS, 0, 0,
            SMTO_ABORTIFHUNG, 10000, &reply))
            return FALSE;
    }

    for (ULONG i = 0; i < RTL_NUMBER_OF(order); i++)
    {
        if (!ReadColumn(order[i], &column) || !column.Visible || column.DisplayIndex != i)
        {
            fprintf(stderr, "Column %lu visibility/order mismatch at %lu\n", order[i], i);
            return FALSE;
        }
    }
    if (!ReadColumn(PHPRTLC_USERNAME, &column) || column.Visible)
        return FALSE;
    const struct { ULONG Id; PCWSTR Title; } memoryColumns[] = {
        { PHPRTLC_WORKINGSET, L"RAM (WS)" },
        { PHPRTLC_PRIVATEBYTES, L"Commit" },
        { PHPRTLC_PRIVATEWS, L"Private RAM" }
    };
    for (ULONG c = 0; c < RTL_NUMBER_OF(memoryColumns); c++)
    {
        WCHAR title[128] = {0};
        LONG width;

        if (!ReadColumn(memoryColumns[c].Id, &column))
            return FALSE;
        width = column.Width;
        for (SIZE_T i = 0; i < RTL_NUMBER_OF(title) - 1; i++)
        {
            if (!ReadRemote((PVOID)(column.Text + i), &title[i], sizeof(WCHAR)))
                return FALSE;
            if (!title[i])
                break;
        }
        if (wcscmp(title, memoryColumns[c].Title) != 0)
        {
            fwprintf(stderr, L"Unexpected memory column title: %s\n", title);
            return FALSE;
        }
        // Use the control's own font/margins to check the headers fit, then restore the fixture width.
        SendMessageW(ProcessTree, TNM_AUTOSIZECOLUMN, memoryColumns[c].Id, TN_AUTOSIZE_SAMPLED_ROWS);
        if (!ReadColumn(memoryColumns[c].Id, &column) || !SetColumnWidth(memoryColumns[c].Id, width))
            return FALSE;
        if (column.Width > width)
        {
            fwprintf(stderr, L"Memory column %s requires %ld pixels; only %ld available\n", title, column.Width, width);
            return FALSE;
        }
    }
    puts("PASS: short English memory headers fit their columns using the control's own text measurements");
    puts(apply ? "PASS: RAM/private-RAM columns shown, reordered and saved" :
        "PASS: column visibility/order and RAM label survived application restart");
    return TRUE;
}

static BOOL ReadText(PPH_STRING address, PWSTR buffer, SIZE_T capacity)
{
    PH_STRINGREF text;
    SIZE_T bytes;

    buffer[0] = UNICODE_NULL;
    if (!address)
        return TRUE;
    if (!ReadRemote(address, &text, sizeof(text)))
        return FALSE;
    bytes = min(text.Length, (capacity - 1) * sizeof(WCHAR));
    if (!bytes)
        return TRUE;
    if (!ReadRemote(text.Buffer, buffer, bytes))
        return FALSE;
    buffer[bytes / sizeof(WCHAR)] = UNICODE_NULL;
    return TRUE;
}

static BOOL CheckRows(DWORD childPid, ULONG *rows)
{
    WCHAR names[64][260] = {0};
    WCHAR files[64][1024] = {0};
    BOOL foundParent = FALSE, foundChild = FALSE;

    *rows = (ULONG)SendMessageW(ProcessTree, TNM_GETFLATNODECOUNT, 0, 0);
    for (ULONG i = 0; i < *rows; i++)
    {
        PH_PROCESS_NODE node;
        PH_PROCESS_ITEM item;
        PVOID remote = (PVOID)SendMessageW(ProcessTree, TNM_GETFLATNODE, i, 0);
        ULONG level;

        if (!ReadRemote(remote, &node, FIELD_OFFSET(PH_PROCESS_NODE, TextCache)) ||
            !ReadRemote(node.ProcessItem, &item, FIELD_OFFSET(PH_PROCESS_ITEM, CommandLine)))
            return FALSE;
        level = node.Node.Level;
        if (level >= RTL_NUMBER_OF(names) ||
            !ReadText(item.ProcessName, names[level], RTL_NUMBER_OF(names[level])) ||
            !ReadText(item.FileName, files[level], RTL_NUMBER_OF(files[level])))
            return FALSE;

        if (level)
        {
            BOOL same = files[level][0] && files[level - 1][0] ?
                _wcsicmp(files[level], files[level - 1]) == 0 :
                _wcsicmp(names[level], names[level - 1]) == 0;
            if (!same)
            {
                fwprintf(stderr, L"Unexpected application nesting: %s -> %s\n", names[level - 1], names[level]);
                return FALSE;
            }
        }
        if (HandleToUlong(node.ProcessId) == GetCurrentProcessId())
            foundParent = level == 0;
        if (HandleToUlong(node.ProcessId) == childPid)
            foundChild = level == 1;
    }
    return foundParent && foundChild;
}

static BOOL ReadRootOrder(PULONG_PTR order, ULONG capacity, PULONG count, PVOID *fixture)
{
    ULONG rows = (ULONG)SendMessageW(ProcessTree, TNM_GETFLATNODECOUNT, 0, 0);

    *count = 0;
    *fixture = NULL;
    for (ULONG i = 0; i < rows; i++)
    {
        PH_PROCESS_NODE node;
        PVOID remote = (PVOID)SendMessageW(ProcessTree, TNM_GETFLATNODE, i, 0);

        if (!ReadRemote(remote, &node, FIELD_OFFSET(PH_PROCESS_NODE, TextCache)))
            return FALSE;
        if (node.Node.Level != 0)
            continue;
        if (*count >= capacity)
            return FALSE;
        order[(*count)++] = (ULONG_PTR)node.ProcessId;
        if (HandleToUlong(node.ProcessId) == GetCurrentProcessId())
            *fixture = remote;
    }
    return *fixture != NULL;
}

static BOOL CheckExpansionOrder(ULONG column, PH_SORT_ORDER sortOrder)
{
    ULONG_PTR before[4096], after[4096];
    ULONG beforeCount, afterCount;
    PVOID fixture, afterFixture;

    SendMessageW(ProcessTree, TNM_SETSORT, column, sortOrder);
    if (!ReadRootOrder(before, RTL_NUMBER_OF(before), &beforeCount, &fixture))
        return FALSE;
    SendMessageW(ProcessTree, TNM_SETNODEEXPANDED, TRUE, (LPARAM)fixture);
    if (!ReadRootOrder(after, RTL_NUMBER_OF(after), &afterCount, &afterFixture) ||
        beforeCount != afterCount || memcmp(before, after, beforeCount * sizeof(ULONG_PTR)) != 0)
    {
        fprintf(stderr, "Expanding moved application groups (column %lu, order %u)\n", column, sortOrder);
        return FALSE;
    }
    SendMessageW(ProcessTree, TNM_SETNODEEXPANDED, FALSE, (LPARAM)fixture);
    if (!ReadRootOrder(after, RTL_NUMBER_OF(after), &afterCount, &afterFixture) ||
        beforeCount != afterCount || memcmp(before, after, beforeCount * sizeof(ULONG_PTR)) != 0)
    {
        fprintf(stderr, "Collapsing moved application groups (column %lu, order %u)\n", column, sortOrder);
        return FALSE;
    }
    return TRUE;
}

static BOOL ReadGroupWorkingSet(PVOID remote, SIZE_T *bytes, ULONG depth)
{
    PH_PROCESS_NODE node;
    PH_LIST children;

    if (depth > 64 || !ReadRemote(remote, &node, sizeof(node)) ||
        !ReadRemote((PBYTE)node.ProcessItem + FIELD_OFFSET(PH_PROCESS_ITEM, VmCounters.WorkingSetSize), bytes, sizeof(*bytes)) ||
        !ReadRemote(node.GroupChildren, &children, sizeof(children)) || children.Count > 8192)
        return FALSE;
    for (ULONG i = 0; i < children.Count; i++)
    {
        PVOID child;
        SIZE_T childBytes;

        if (!ReadRemote(children.Items + i, &child, sizeof(child)) ||
            !ReadGroupWorkingSet(child, &childBytes, depth + 1))
            return FALSE;
        *bytes += childBytes;
    }
    return TRUE;
}

static BOOL CheckWorkingSetSort(PH_SORT_ORDER order)
{
    ULONG rows;
    SIZE_T previous = 0;
    BOOL first = TRUE;

    SendMessageW(ProcessTree, TNM_SETSORT, PHPRTLC_WORKINGSET, order);
    rows = (ULONG)SendMessageW(ProcessTree, TNM_GETFLATNODECOUNT, 0, 0);
    for (ULONG i = 0; i < rows; i++)
    {
        PH_PROCESS_NODE node;
        SIZE_T bytes;
        PVOID remote = (PVOID)SendMessageW(ProcessTree, TNM_GETFLATNODE, i, 0);

        if (!ReadRemote(remote, &node, FIELD_OFFSET(PH_PROCESS_NODE, TextCache)))
            return FALSE;
        if (node.Node.Level)
            continue;
        if (!ReadGroupWorkingSet(remote, &bytes, 0))
            return FALSE;
        if (!first && ((order == AscendingSortOrder && previous > bytes) ||
            (order == DescendingSortOrder && previous < bytes)))
        {
            fputs("RAM group order does not match resident working-set totals\n", stderr);
            return FALSE;
        }
        previous = bytes;
        first = FALSE;
    }
    return !first;
}

static BOOL CheckCoreTabs(VOID)
{
    const ULONG tabs[] = {1, 2, 0, 1, 0}; // Services, Network, Processes, repeat.
    ULONG serviceRows = 0, networkRows = 0;

    for (ULONG i = 0; i < RTL_NUMBER_OF(tabs); i++)
    {
        DWORD_PTR reply;

        if (!SendMessageTimeoutW(MainWindow, WM_PH_SELECT_NODE, 1, tabs[i],
            SMTO_ABORTIFHUNG, 5000, &reply))
        {
            fprintf(stderr, "Tab %lu did not finish initialization\n", tabs[i]);
            return FALSE;
        }
        ProcessTree = NULL;
        EnumChildWindows(MainWindow, FindTree, 0);
        if (!ProcessTree)
            return FALSE;
        if (tabs[i] == 1)
        {
            serviceRows = (ULONG)SendMessageW(ProcessTree, TNM_GETFLATNODECOUNT, 0, 0);
            if (!serviceRows)
                return FALSE;
        }
        else if (tabs[i] == 2)
        {
            for (ULONG retry = 0; retry < 20; retry++)
            {
                networkRows = (ULONG)SendMessageW(ProcessTree, TNM_GETFLATNODECOUNT, 0, 0);
                if (networkRows)
                    break;
                Sleep(100);
            }
            if (!networkRows)
            {
                fputs("Network provider returned no rows\n", stderr);
                return FALSE;
            }
        }
    }
    printf("PASS: Services/Network initialized with %lu/%lu rows; core tab switching completed without assertions\n", serviceRows, networkRows);
    return TRUE;
}

static BOOL CheckDefaultPlugins(HANDLE process)
{
    const PCWSTR expected[] = {L"AgentTools.dll", L"DotNetTools.dll", L"ExtendedNotifications.dll",
        L"ExtendedServices.dll", L"ExtendedTools.dll", L"HardwareDevices.dll", L"NetworkTools.dll",
        L"OnlineChecks.dll", L"ToolStatus.dll", L"Updater.dll", L"UserNotes.dll", L"WindowExplorer.dll"};
    HMODULE modules[512];
    DWORD bytes;

    if (!EnumProcessModules(process, modules, sizeof(modules), &bytes) || bytes > sizeof(modules))
        return FALSE;
    for (ULONG i = 0; i < RTL_NUMBER_OF(expected); i++)
    {
        BOOL found = FALSE;
        for (ULONG j = 0; j < bytes / sizeof(HMODULE); j++)
        {
            WCHAR name[MAX_PATH];
            if (GetModuleBaseNameW(process, modules[j], name, RTL_NUMBER_OF(name)) &&
                _wcsicmp(name, expected[i]) == 0)
            {
                found = TRUE;
                break;
            }
        }
        if (!found)
        {
            fwprintf(stderr, L"Missing plugin: %s\n", expected[i]);
            return FALSE;
        }
    }
    puts("PASS: all 12 default plugins loaded");
    return TRUE;
}

static HWND LanguageCombo;
static HWND OptionsWindow;

static BOOL CALLBACK FindLanguageCombo(HWND window, LPARAM parameter)
{
    UNREFERENCED_PARAMETER(parameter);
    if (GetDlgCtrlID(window) == IDC_UI_LANGUAGE)
    {
        LanguageCombo = window;
        return FALSE;
    }
    return TRUE;
}

static BOOL CALLBACK FindOptions(HWND window, LPARAM parameter)
{
    DWORD pid;
    UNREFERENCED_PARAMETER(parameter);
    GetWindowThreadProcessId(window, &pid);
    if (pid == TargetPid && GetDlgItem(window, IDC_SECTIONTREE) && GetDlgItem(window, IDD_CONTAINER))
    {
        OptionsWindow = window;
        EnumChildWindows(window, FindLanguageCombo, 0);
        return FALSE;
    }
    return TRUE;
}

static BOOL CheckLanguage(PCWSTR specification)
{
    // Expected captions come from the independently validated locale JSON.
    // Format: locale|RAM|Commit|Private RAM|Options|selection index.
    WCHAR data[1024], text[256];
    PWSTR fields[6], next;
    ULONG ids[] = {PHPRTLC_WORKINGSET, PHPRTLC_PRIVATEBYTES, PHPRTLC_PRIVATEWS};
    if (wcscpy_s(data, RTL_NUMBER_OF(data), specification) != 0)
        return FALSE;
    next = data;
    for (ULONG i = 0; i < RTL_NUMBER_OF(fields); i++)
    {
        fields[i] = next;
        PWSTR delimiter = wcschr(next, L'|');
        if (i + 1 < RTL_NUMBER_OF(fields))
        {
            if (!delimiter)
                return FALSE;
            *delimiter = UNICODE_NULL;
            next = delimiter + 1;
        }
    }
    if (!!(GetWindowLongPtrW(MainWindow, GWL_EXSTYLE) & WS_EX_LAYOUTRTL) != (wcscmp(fields[0], L"ar") == 0) ||
        (GetWindowLongPtrW(ProcessTree, GWL_EXSTYLE) & WS_EX_LAYOUTRTL))
        return FALSE;
    if (!SetColumnVisible(PHPRTLC_PRIVATEWS, TRUE))
        return FALSE;
    for (ULONG i = 0; i < RTL_NUMBER_OF(ids); i++)
    {
        PH_TREENEW_COLUMN column;
        LONG width;
        if (!ReadHeader(ids[i], text, RTL_NUMBER_OF(text)) || wcscmp(text, fields[i + 1]) != 0)
        {
            fwprintf(stderr, L"Locale %s header mismatch: %s / %s\n", fields[0], text, fields[i + 1]);
            return FALSE;
        }
        if (!ReadColumn(ids[i], &column))
            return FALSE;
        width = column.Width;
        SendMessageW(ProcessTree, TNM_AUTOSIZECOLUMN, ids[i], TN_AUTOSIZE_SAMPLED_ROWS);
        if (!ReadColumn(ids[i], &column) || !SetColumnWidth(ids[i], width) || column.Width > width)
        {
            fwprintf(stderr, L"Locale %s header does not fit: %s\n", fields[0], fields[i + 1]);
            return FALSE;
        }
    }
    SendMessageW(MainWindow, WM_COMMAND, ID_HACKER_OPTIONS, 0);
    OptionsWindow = LanguageCombo = NULL;
    EnumWindows(FindOptions, 0);
    if (!OptionsWindow || !LanguageCombo ||
        SendMessageW(LanguageCombo, CB_GETCOUNT, 0, 0) != 23 ||
        SendMessageW(LanguageCombo, CB_GETCURSEL, 0, 0) != _wtoi(fields[5]) ||
        !GetWindowTextW(OptionsWindow, text, RTL_NUMBER_OF(text)) || wcscmp(text, fields[4]) != 0)
        return FALSE;
    wprintf(L"PASS: %s rendered headers fit; options caption, 22-language selector, and RTL/data layout match\n", fields[0]);
    return TRUE;
}

static BOOL SetLanguage(PCWSTR selectionText)
{
    ULONG selection = wcstoul(selectionText, NULL, 10);
    DWORD_PTR reply;

    if (selection > 22)
        return FALSE;
    SendMessageW(MainWindow, WM_COMMAND, ID_HACKER_OPTIONS, 0);
    OptionsWindow = LanguageCombo = NULL;
    EnumWindows(FindOptions, 0);
    if (!OptionsWindow || !LanguageCombo ||
        SendMessageW(LanguageCombo, CB_SETCURSEL, selection, 0) == CB_ERR)
        return FALSE;
    SendMessageW(GetParent(LanguageCombo), WM_COMMAND,
        MAKEWPARAM(IDC_UI_LANGUAGE, CBN_SELCHANGE), (LPARAM)LanguageCombo);
    if (!SendMessageTimeoutW(MainWindow, WM_PH_SAVE_ALL_SETTINGS, 0, 0,
        SMTO_ABORTIFHUNG, 10000, &reply))
        return FALSE;
    puts("PASS: changed language through the options selector and saved fixture settings");
    return TRUE;
}

int wmain(int argc, wchar_t **argv);

static int LaunchOnPrivateDesktop(PWSTR executable, PWSTR settings, PWSTR mode)
{
    WCHAR desktopName[100], command[2048], pid[20], portableXml[2048], portableJson[2048];
    STARTUPINFOW startup = {sizeof(startup)};
    PROCESS_INFORMATION process = {0};
    HDESK original = GetThreadDesktop(GetCurrentThreadId());
    HDESK desktop;
    int result = 1;

    // Portable settings keep plugin databases beside this isolated fixture EXE.
    // An arbitrary -settings path would still let UserNotes load roaming policies.
    swprintf_s(portableXml, RTL_NUMBER_OF(portableXml), L"%s.settings.xml", executable);
    swprintf_s(portableJson, RTL_NUMBER_OF(portableJson), L"%s.settings.json", executable);
    if ((_wcsicmp(settings, portableXml) != 0 && _wcsicmp(settings, portableJson) != 0) ||
        GetFileAttributesW(settings) == INVALID_FILE_ATTRIBUTES)
    {
        fputs("Use a fresh fixture EXE directory and an existing <EXE>.settings.xml/json portable file\n", stderr);
        return 1;
    }

    swprintf_s(desktopName, RTL_NUMBER_OF(desktopName), L"CodexSI-verify-%lu-%llu", GetCurrentProcessId(), GetTickCount64());
    desktop = CreateDesktopW(desktopName, NULL, NULL, 0,
        DESKTOP_CREATEWINDOW | DESKTOP_ENUMERATE | DESKTOP_READOBJECTS | DESKTOP_WRITEOBJECTS, NULL);
    if (!desktop || !SetThreadDesktop(desktop))
    {
        fputs("Could not create an isolated verification desktop\n", stderr);
        if (desktop) CloseDesktop(desktop);
        return 1;
    }

    // Never call SwitchDesktop: dialogs, menus and focus stay off the input desktop.
    startup.lpDesktop = desktopName;
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    swprintf_s(command, RTL_NUMBER_OF(command), L"\"%s\" -newinstance -nokph -hide -settings \"%s\"", executable, settings);
    if (!CreateProcessW(executable, command, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &startup, &process))
        goto CleanupDesktop;
    if (WaitForInputIdle(process.hProcess, 15000) != 0)
        goto CleanupProcess;
    Sleep(2000);
    if (!CheckDefaultPlugins(process.hProcess))
        goto CleanupProcess;
    puts("PASS: verification runs on a private desktop that is never displayed");
    swprintf_s(pid, RTL_NUMBER_OF(pid), L"%lu", process.dwProcessId);
    PWSTR arguments[] = {L"verify_live.exe", pid, mode};
    result = wmain(3, arguments);

CleanupProcess:
    // Only the instance created above is terminated. User instances are untouched.
    TerminateProcess(process.hProcess, 0);
    WaitForSingleObject(process.hProcess, 5000);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
CleanupDesktop:
    SetThreadDesktop(original);
    CloseDesktop(desktop);
    return result;
}

int wmain(int argc, wchar_t **argv)
{
    WCHAR executable[MAX_PATH], command[MAX_PATH + 32];
    STARTUPINFOW startup = {sizeof(startup)};
    PROCESS_INFORMATION child = {0};
    ULONG cpuRows = 0, memoryRows = 0;
    int result = 1;

    if (argc == 5 && wcscmp(argv[1], L"--launch-hidden") == 0)
        return LaunchOnPrivateDesktop(argv[2], argv[3], argv[4]);

    if (argc == 2 && wcscmp(argv[1], L"--child") == 0)
    {
        const SIZE_T bytes = 64 * 1024 * 1024;
        volatile BYTE *memory = VirtualAlloc(NULL, bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        ULONGLONG end = GetTickCount64() + 60000;

        if (!memory)
            return 4;
        for (SIZE_T i = 0; i < bytes; i += 4096)
            memory[i] = 1;
        // Give this group a measured CPU/memory total larger than its parent alone.
        // The task-owned parent terminates this fixture in Cleanup after the check.
        while (GetTickCount64() < end)
            YieldProcessor();
        VirtualFree((PVOID)memory, 0, MEM_RELEASE);
        return 0;
    }
    if (argc != 2 && !(argc == 3 && (wcscmp(argv[2], L"--tabs") == 0 ||
        wcscmp(argv[2], L"--columns-set") == 0 || wcscmp(argv[2], L"--columns-check") == 0 ||
        wcscmp(argv[2], L"--memory") == 0 || wcsncmp(argv[2], L"--migrate-", 10) == 0 ||
        wcsncmp(argv[2], L"--language:", 11) == 0 ||
        wcsncmp(argv[2], L"--language-set:", 15) == 0)))
        return 2;
    TargetPid = wcstoul(argv[1], NULL, 10);
    ULONG access = PROCESS_VM_READ | PROCESS_QUERY_INFORMATION;
    if (argc == 3 && (wcsncmp(argv[2], L"--columns-", 10) == 0 || wcsncmp(argv[2], L"--migrate-", 10) == 0 ||
        wcsncmp(argv[2], L"--language:", 11) == 0 ||
        wcsncmp(argv[2], L"--language-set:", 15) == 0))
        access |= PROCESS_VM_WRITE | PROCESS_VM_OPERATION;
    Target = OpenProcess(access, FALSE, TargetPid);
    if (!Target)
        return 3;
    if (argc == 3 && wcscmp(argv[2], L"--memory") != 0)
    {
        EnumWindows(FindMain, 0);
        result = MainWindow && (wcscmp(argv[2], L"--tabs") == 0 ? CheckCoreTabs() :
            wcsncmp(argv[2], L"--language:", 11) == 0 ? CheckLanguage(argv[2] + 11) :
            wcsncmp(argv[2], L"--language-set:", 15) == 0 ? SetLanguage(argv[2] + 15) :
            wcsncmp(argv[2], L"--migrate-", 10) == 0 ? CheckMigration(argv[2]) :
            CheckColumns(wcscmp(argv[2], L"--columns-set") == 0)) ? 0 : 1;
        CloseHandle(Target);
        return result;
    }
    GetModuleFileNameW(NULL, executable, RTL_NUMBER_OF(executable));
    swprintf_s(command, RTL_NUMBER_OF(command), L"\"%s\" --child", executable);
    if (!CreateProcessW(executable, command, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &startup, &child))
        goto Cleanup;

    Sleep(4000); /* Let the task-owned instance discover this fixture pair. */
    EnumWindows(FindMain, 0);
    if (!ProcessTree)
    {
        fputs("Process tree window not found\n", stderr);
        goto Cleanup;
    }
    SendMessageW(MainWindow, WM_COMMAND, ID_VIEW_UPDATEAUTOMATICALLY, 0);
    Sleep(100); // Drain any update already posted before the pause.
    SendMessageW(MainWindow, WM_COMMAND, ID_VIEW_COLLAPSEALL, 0);
    if (!CheckExpansionOrder(PHPRTLC_CPU, DescendingSortOrder) ||
        !CheckExpansionOrder(PHPRTLC_CPU, AscendingSortOrder) ||
        !CheckExpansionOrder(PHPRTLC_PRIVATEBYTES, DescendingSortOrder) ||
        !CheckExpansionOrder(PHPRTLC_PRIVATEBYTES, AscendingSortOrder) ||
        !CheckExpansionOrder(PHPRTLC_WORKINGSET, DescendingSortOrder) ||
        !CheckExpansionOrder(PHPRTLC_WORKINGSET, AscendingSortOrder) ||
        !CheckWorkingSetSort(AscendingSortOrder) || !CheckWorkingSetSort(DescendingSortOrder))
        goto Cleanup;
    puts("PASS: RAM ordering matches resident totals; CPU/commit/RAM group order survives expansion in both directions");
    SendMessageW(MainWindow, WM_COMMAND, ID_VIEW_EXPANDALL, 0);
    SendMessageW(ProcessTree, TNM_SETSORT, PHPRTLC_CPU, DescendingSortOrder);
    if (!CheckRows(child.dwProcessId, &cpuRows))
    {
        fputs("CPU grouping check failed\n", stderr);
        goto Cleanup;
    }
    SendMessageW(ProcessTree, TNM_SETSORT, PHPRTLC_PRIVATEBYTES, DescendingSortOrder);
    if (!CheckRows(child.dwProcessId, &memoryRows))
    {
        fputs("Memory grouping check failed\n", stderr);
        goto Cleanup;
    }
    printf("PASS: live CPU/memory tree (%lu/%lu rows); every nested row belongs to the same executable; fixture parent is top-level and child is grouped\n", cpuRows, memoryRows);
    result = 0;

Cleanup:
    if (child.hProcess)
    {
        TerminateProcess(child.hProcess, 0); /* Only the fixture created above. */
        WaitForSingleObject(child.hProcess, 5000);
        CloseHandle(child.hProcess);
        CloseHandle(child.hThread);
    }
    CloseHandle(Target);
    return result;
}
