/* Headless check of a task-owned System Informer instance. Compile with the core
 * headers, then run: verify_live.exe <SystemInformer PID> [--tabs]. No process actions are
 * invoked: only the instance's view sorting, expansion, and update pause change.
 */
#include <phapp.h>
#include <proctree.h>
#include <procprv.h>
#include <mainwnd.h>
#include "../../../SystemInformer/resource.h"
#include <stdio.h>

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

static BOOL CheckCoreTabs(VOID)
{
    const ULONG tabs[] = {1, 2, 0, 1, 0}; // Services, Network, Processes, repeat.
    ULONG serviceRows = 0;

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
    }
    printf("PASS: Services initialized with %lu rows; Services/Network/Processes tab switching completed without assertions\n", serviceRows);
    return TRUE;
}

int wmain(int argc, wchar_t **argv)
{
    WCHAR executable[MAX_PATH], command[MAX_PATH + 32];
    STARTUPINFOW startup = {sizeof(startup)};
    PROCESS_INFORMATION child = {0};
    ULONG cpuRows = 0, memoryRows = 0;
    int result = 1;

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
    if (argc != 2 && !(argc == 3 && wcscmp(argv[2], L"--tabs") == 0))
        return 2;
    TargetPid = wcstoul(argv[1], NULL, 10);
    Target = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, TargetPid);
    if (!Target)
        return 3;
    if (argc == 3)
    {
        EnumWindows(FindMain, 0);
        result = MainWindow && CheckCoreTabs() ? 0 : 1;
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
        !CheckExpansionOrder(PHPRTLC_PRIVATEBYTES, AscendingSortOrder))
        goto Cleanup;
    puts("PASS: expanding/collapsing preserves CPU/memory group order in both directions");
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
