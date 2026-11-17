"""Run focused native regressions with `python tools/tests/process-tree/test_grouping.py`.

Requires cl.exe on PATH (a Visual Studio x64 developer prompt). The small harness
extracts production function bodies so it exercises their behavior without starting
System Informer, querying real processes, or linking the complete application.
"""

import pathlib
import re
import shutil
import subprocess
import tempfile


ROOT = pathlib.Path(__file__).resolve().parents[3]
SOURCE = (ROOT / "SystemInformer/proctree.c").read_text(encoding="utf-8")


def function(name):
    match = re.search(
        rf"\n(?:static |FORCEINLINE )?(?:VOID|BOOLEAN|ULONG|PPH_LIST|PPH_PROCESS_NODE) {name}\([^;]*?\n    \)\n\{{",
        SOURCE,
    )
    if not match:
        raise ValueError(f"Production function not found: {name}")
    start = match.start() + 1
    brace = SOURCE.index("{", match.start())
    depth = 1
    end = brace + 1
    while depth:
        depth += (SOURCE[end] == "{") - (SOURCE[end] == "}")
        end += 1
    return SOURCE[start:end]


PREAMBLE = r"""
#include <assert.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#ifndef _In_
#define _In_
#define _Inout_
#endif
#define FORCEINLINE static
#define TRUE 1
#define FALSE 0
#define ASSUME_NO_DEFAULT abort()
#define DEFAULT_UNREACHABLE default: abort()
#define STATUS_INVALID_PARAMETER 1
#define PTR_ADD_OFFSET(p, n) ((char *)(p) + (n))
#define RTL_NUMBER_OF(array) (sizeof(array) / sizeof((array)[0]))
typedef void VOID, *PVOID;
typedef int BOOLEAN;
typedef unsigned long ULONG, *PULONG;
typedef uint64_t ULONG64, *PULONG64;
typedef uintptr_t ULONG_PTR, *PULONG_PTR;
typedef size_t SIZE_T;
typedef float FLOAT, *PFLOAT;
typedef const wchar_t *PPH_STRING;
typedef struct { ULONG Count; PVOID *Items; } PH_LIST, *PPH_LIST;
typedef struct { BOOLEAN Expanded, Selected; ULONG Index, Level; BOOLEAN Visible; } PH_TREENEW_NODE, *PPH_TREENEW_NODE;
typedef struct {
    PPH_STRING FileName, ProcessName;
    FLOAT CpuUsage;
    struct { ULONG_PTR PagefileUsage, WorkingSetSize; } VmCounters;
} PH_PROCESS_ITEM, *PPH_PROCESS_ITEM;
typedef struct _NODE {
    PH_TREENEW_NODE Node;
    PPH_PROCESS_ITEM ProcessItem;
    PH_LIST *Children;
    struct _NODE *Parent;
    BOOLEAN GroupCollapseInitialized;
    PH_LIST *GroupChildren;
} PH_PROCESS_NODE, *PPH_PROCESS_NODE;
typedef enum { NoSortOrder, AscendingSortOrder, DescendingSortOrder } PH_SORT_ORDER;
typedef enum { AggregateTypeFloat, AggregateTypeInt32, AggregateTypeInt64, AggregateTypeIntPtr } PH_AGGREGATE_TYPE;
typedef enum { AggregateProcessItem, AggregateProcessNode } PH_AGGREGATE_LOCATION;
typedef struct {
    PPH_TREENEW_NODE Node;
    PPH_TREENEW_NODE *Children;
    ULONG NumberOfChildren;
} PH_TREENEW_GET_CHILDREN, *PPH_TREENEW_GET_CHILDREN;
static ULONG PhCsGroupProcesses, PhCsSortChildProcesses, PhCsSortRootProcesses, PhCsPropagateCpuUsage;
static PH_SORT_ORDER ProcessTreeListSortOrder;
static ULONG ProcessTreeListSortColumn;
static PPH_LIST ProcessNodeList, ProcessNodeRootList, ProcessNodeGroupRootList;
static BOOLEAN ProcessNodeGroupsDirty;
static PVOID ProcessTreeListHandle;
enum { PHPRTLC_NAME = 0, PHPRTLC_PID = 1, PHPRTLC_CPU = 2,
    PHPRTLC_PRIVATEBYTES = 4, PHPRTLC_WORKINGSET = 12, TreeNewSelectionChanged = 999 };
static BOOLEAN PhIsNullOrEmptyString(PPH_STRING s) { return !s || !*s; }
static BOOLEAN PhEqualString(PPH_STRING a, PPH_STRING b, BOOLEAN ignoreCase) { (void)ignoreCase; return _wcsicmp(a, b) == 0; }
static VOID PhRaiseStatus(int status) { (void)status; abort(); }
static VOID PhpProcessTreeNewCallback(PVOID a, int b, PVOID c, PVOID d, PVOID e) { (void)a; (void)b; (void)c; (void)d; (void)e; }
static VOID PhClearList(PPH_LIST list) { list->Count = 0; }
static VOID PhAddItemList(PPH_LIST list, PVOID item) { assert(list->Count < 8); list->Items[list->Count++] = item; }
static ULONG PhFindItemList(PPH_LIST list, PVOID item) { for (ULONG i = 0; i < list->Count; ++i) if (list->Items[i] == item) return i; return ULONG_MAX; }
static VOID PhRemoveItemList(PPH_LIST list, ULONG at) { assert(at < list->Count); for (ULONG i = at + 1; i < list->Count; ++i) list->Items[i - 1] = list->Items[i]; --list->Count; }
typedef struct { PVOID *Items; SIZE_T Count; } PH_ARRAY, *PPH_ARRAY;
static VOID PhInitializeArray(PPH_ARRAY array, SIZE_T elementSize, SIZE_T capacity) { (void)elementSize; (void)capacity; array->Items = calloc(64, sizeof(PVOID)); assert(array->Items); array->Count = 0; }
static VOID PhAddItemArray(PPH_ARRAY array, PVOID item) { assert(array->Count < 64); array->Items[array->Count++] = *(PVOID *)item; }
static SIZE_T PhFinalArrayCount(PPH_ARRAY array) { return array->Count; }
static PVOID PhFinalArrayItems(PPH_ARRAY array) { return array->Items; }
"""


def harness():
    bodies = [function(name) for name in (
        "PhpIsSameProcessGroup", "PhpRebuildProcessNodeGroups", "PhpUpdateProcessNodeGroup",
        "PhpGetProcessNodeChildren", "PhpGetProcessNodeParent", "PhpGetProcessNodeRootList",
        "PhpInitializeProcessNodeGrouping", "PhpIsProcessTreeHierarchical",
        "PhpShouldAggregateProcessNode", "PhpDeselectHiddenProcessNodes",
        "PhpIsProcessNodeCoveredBySelection", "PhpAddAndPropagateProcessItems", "PhGetSelectedAndPropagateProcessItems",
        "PhpAccumulateField", "PhpAggregateField", "PhAggregateProcessFieldIfNeeded", "PhpAggregateFieldTotal",
        "PhpBuildRamColumnOrder",
    )]
    helpers = "\n".join(body[:body.index("{")] + ";" for body in bodies)
    helpers += "\n" + "\n".join(bodies)
    # Use the production callback's list-selection logic, before column dispatch.
    children = SOURCE.split("case TreeNewGetChildren:", 1)[1]
    children = children.split("            if (sortList)", 1)[0]
    get_children = """
static PPH_LIST get_children(PPH_TREENEW_GET_CHILDREN Parameter1) {
    PPH_PROCESS_NODE node;
""" + children + "\nreturn sortList; } }\n"
    middle = SOURCE.split("// Hidden descendants have stale indices.", 1)[1]
    middle = middle.split("TreeNew_SelectRange(ProcessTreeListHandle, mouseEvent->Node->Index, lastChildIndex);", 1)[0]
    middle = middle[middle.index("for (ULONG") :]
    middle_click = r"""
static PPH_TREENEW_NODE flat[8];
static ULONG flatCount;
#define TreeNew_GetFlatNode(handle, index) flat[index]
static ULONG middle_click_end(PPH_PROCESS_NODE node) {
    ULONG count = flatCount, lastChildIndex = node->Node.Index;
""" + middle + "return lastChildIndex; }\n"
    return PREAMBLE + helpers + get_children + middle_click + TESTS


TESTS = r"""
static void expect_ram_order(const ULONG *input, ULONG count, const ULONG *expected, ULONG expectedCount) {
    ULONG original[20] = {0}, result[22] = {0};
    assert(count <= 20);
    if (count) memcpy(original, input, count * sizeof(ULONG));
    assert(PhpBuildRamColumnOrder(original, count, result) == expectedCount);
    assert(memcmp(result, expected, expectedCount * sizeof(ULONG)) == 0);
    if (count) assert(memcmp(original, input, count * sizeof(ULONG)) == 0);
}
static void test_ram_migration_order(void) {
    ULONG old1[] = {1,2,3,4,5,6}, want1[] = {1,2,3,12,4,5,6};
    ULONG old2[] = {1,12,4,2}, want2[] = {1,12,4,2};
    ULONG old3[] = {12,2,9001,4,1}, want3[] = {2,9001,12,4,1};
    ULONG old4[] = {1,12,9001,2}, want4[] = {1,12,4,9001,2};
    ULONG old5[] = {0,2,9001,1,6}, want5[] = {0,2,12,4,9001,1,6};
    ULONG old6[] = {0,9001,1,6}, want6[] = {0,9001,1,12,4,6};
    ULONG old7[] = {0,9001,6}, want7[] = {0,12,4,9001,6};
    ULONG old8[] = {9001,6}, want8[] = {12,4,9001,6};
    ULONG old9[] = {1,12,12,4,4,9001}, want9[] = {1,12,4,9001};
    ULONG empty[] = {12,4};
    expect_ram_order(old1, 6, want1, 7);
    expect_ram_order(old2, 4, want2, 4);
    expect_ram_order(old3, 5, want3, 5);
    expect_ram_order(old4, 4, want4, 5);
    expect_ram_order(old5, 5, want5, 7);
    expect_ram_order(old6, 4, want6, 6);
    expect_ram_order(old7, 3, want7, 5);
    expect_ram_order(old8, 2, want8, 4);
    expect_ram_order(old9, 6, want9, 4);
    expect_ram_order(NULL, 0, empty, 2);
}
static float cpu(PPH_PROCESS_NODE node) {
    float result = 0;
    PhAggregateProcessFieldIfNeeded(node, AggregateTypeFloat, AggregateProcessItem,
        node->ProcessItem, offsetof(PH_PROCESS_ITEM, CpuUsage), &result);
    return result;
}
static uintptr_t memory(PPH_PROCESS_NODE node) {
    uintptr_t result = 0;
    PhAggregateProcessFieldIfNeeded(node, AggregateTypeIntPtr, AggregateProcessItem,
        node->ProcessItem, offsetof(PH_PROCESS_ITEM, VmCounters.PagefileUsage), &result);
    return result;
}
static uintptr_t resident(PPH_PROCESS_NODE node) {
    uintptr_t result = 0;
    PhAggregateProcessFieldIfNeeded(node, AggregateTypeIntPtr, AggregateProcessItem,
        node->ProcessItem, offsetof(PH_PROCESS_ITEM, VmCounters.WorkingSetSize), &result);
    return result;
}
int main(void) {
    test_ram_migration_order();
    PH_PROCESS_ITEM a = {L"C:\\Apps\\app.exe", L"app.exe", .01f, {100}};
    PH_PROCESS_ITEM b = {L"C:\\Apps\\APP.exe", L"app.exe", .50f, {1000}};
    PH_PROCESS_ITEM c = {L"C:\\Apps\\app.exe", L"app.exe", .10f, {200}};
    PH_PROCESS_ITEM d = {L"C:\\Other\\app.exe", L"app.exe", .20f, {500}};
    PH_PROCESS_ITEM e = {L"C:\\Windows\\explorer.exe", L"explorer.exe", .005f, {40}};
    a.VmCounters.WorkingSetSize = 11; b.VmCounters.WorkingSetSize = 17;
    c.VmCounters.WorkingSetSize = 3; d.VmCounters.WorkingSetSize = 200;
    e.VmCounters.WorkingSetSize = 2;
    PH_LIST empty = {0, NULL};
    PVOID groupStorage[6][8] = {0}, groupRootItems[8] = {0};
    PH_LIST groupChildren[6] = {{0, groupStorage[0]}, {0, groupStorage[1]},
        {0, groupStorage[2]}, {0, groupStorage[3]}, {0, groupStorage[4]}, {0, groupStorage[5]}};
    PH_LIST groupRoots = {0, groupRootItems};
    PH_PROCESS_NODE root = {{TRUE, FALSE, 0, 0}, &a, &empty, NULL, FALSE, &groupChildren[0]};
    PH_PROCESS_NODE child = {{TRUE, TRUE, 1, 1}, &b, &empty, &root, FALSE, &groupChildren[1]};
    PH_PROCESS_NODE grand = {{TRUE, TRUE, 2, 2}, &c, &empty, &child, FALSE, &groupChildren[2]};
    PH_PROCESS_NODE other = {{TRUE, TRUE, 3, 0}, &d, &empty, NULL, FALSE, &groupChildren[3]};
    PH_PROCESS_NODE explorer = {{TRUE, FALSE, 4, 0}, &e, &empty, NULL, FALSE, &groupChildren[4]};
    PH_PROCESS_NODE extra = {{TRUE, FALSE, 5, 1}, &c, &empty, &root, FALSE, &groupChildren[5]};
    PVOID rootChildren[8] = {&child}, childChildren[] = {&grand};
    PH_LIST first = {1, rootChildren}, second = {1, childChildren};
    PVOID allItems[8] = {&root, &child, &grand, &other, &explorer}, roots[] = {&explorer};
    PVOID launchedItems[] = {&root, &other};
    PH_LIST all = {5, allItems}, top = {1, roots}, launched = {2, launchedItems};
    PH_TREENEW_GET_CHILDREN query = {0};
    root.Children = &first; child.Children = &second;
    explorer.Children = &launched; root.Parent = &explorer; other.Parent = &explorer;
    ProcessNodeList = &all; ProcessNodeRootList = &top;
    for (ULONG i = 0; i < all.Count; ++i)
        ((PPH_PROCESS_NODE)all.Items[i])->Node.Visible = TRUE;
    ProcessNodeGroupRootList = &groupRoots; ProcessNodeGroupsDirty = TRUE;
    ProcessTreeListSortOrder = DescendingSortOrder;
    PhCsGroupProcesses = TRUE;

    PhpRebuildProcessNodeGroups();
    PhpInitializeProcessNodeGrouping(&root);
    PhpInitializeProcessNodeGrouping(&child);
    assert(!root.Node.Expanded && !child.Node.Expanded);
    assert(explorer.Node.Expanded && explorer.GroupChildren->Count == 0);
    assert(PhpGetProcessNodeParent(&root) == NULL && PhpGetProcessNodeParent(&other) == NULL);
    assert(root.Parent == &explorer && other.Parent == &explorer); /* Preserve OS parent links. */
    root.Node.Expanded = TRUE;
    PhpInitializeProcessNodeGrouping(&root);
    assert(root.Node.Expanded); /* Respect manual expansion as more children arrive. */
    root.Node.Expanded = FALSE;
    assert(fabsf(cpu(&root) - .61f) < .0001f && memory(&root) == 1300);
    assert(resident(&root) == 31 && resident(&root) < resident(&other));
    assert(memory(&root) > memory(&other)); /* Resident RAM and private commit rank differently. */
    explorer.Node.Expanded = FALSE;
    assert(fabsf(cpu(&explorer) - .005f) < .0001f && memory(&explorer) == 40);
    explorer.Node.Expanded = TRUE;
    assert(cpu(&root) > cpu(&other) && memory(&root) > memory(&other));
    root.Node.Expanded = TRUE;
    assert(fabsf(cpu(&root) - .61f) < .0001f && memory(&root) == 1300);
    assert(resident(&root) == 31 && resident(&root) < resident(&other));
    assert(cpu(&root) > cpu(&other) && memory(&root) > memory(&other));
    child.Node.Expanded = TRUE;
    assert(fabsf(cpu(&root) - .61f) < .0001f && memory(&root) == 1300);
    assert(fabsf(cpu(&child) - .60f) < .0001f && memory(&child) == 1200);
    assert(resident(&child) == 20 && resident(&root) == 31);
    {
        ULONG_PTR headerTotal = 0;
        for (ULONG i = 0; i < all.Count; ++i) {
            PPH_PROCESS_NODE item = all.Items[i];
            PhpAggregateFieldTotal(item, AggregateTypeIntPtr, item->ProcessItem,
                offsetof(PH_PROCESS_ITEM, VmCounters.WorkingSetSize), &headerTotal);
        }
        assert(headerTotal == 233); /* Count each process once, not parent aggregate + children. */
    }
    child.Node.Expanded = FALSE;
    /* Expanded group selection includes its total without counting selected children twice. */
    {
        PPH_PROCESS_ITEM *selected;
        ULONG count;

        root.Node.Selected = TRUE; child.Node.Selected = TRUE; grand.Node.Selected = TRUE;
        other.Node.Selected = FALSE;
        PhGetSelectedAndPropagateProcessItems(&selected, &count);
        assert(count == 3);
        ULONG_PTR bytes = 0, ram = 0;
        for (ULONG i = 0; i < count; ++i) {
            bytes += selected[i]->VmCounters.PagefileUsage;
            ram += selected[i]->VmCounters.WorkingSetSize;
        }
        assert(bytes == 1300 && ram == 31);
        free(selected);
        explorer.Node.Selected = TRUE;
        PhGetSelectedAndPropagateProcessItems(&selected, &count);
        assert(count == 4); /* Explorer cannot cover a separate application selection. */
        free(selected);
        explorer.Node.Selected = FALSE;
        PhCsGroupProcesses = FALSE; child.Node.Selected = FALSE; grand.Node.Selected = FALSE;
        PhGetSelectedAndPropagateProcessItems(&selected, &count);
        assert(count == 1 && selected[0] == &a); /* Flat selection retains per-process meaning. */
        free(selected);
        PhCsGroupProcesses = TRUE; root.Node.Selected = FALSE;
        child.Node.Selected = TRUE; grand.Node.Selected = TRUE; other.Node.Selected = TRUE;
    }
    root.Node.Expanded = FALSE;
    assert(get_children(&query) == &groupRoots && query.NumberOfChildren == 3);
    assert(groupRoots.Items[0] == &root && groupRoots.Items[1] == &other && groupRoots.Items[2] == &explorer);
    query.Node = &root.Node;
    assert(get_children(&query) == root.GroupChildren && query.NumberOfChildren == 1);

    PhCsGroupProcesses = FALSE; PhCsPropagateCpuUsage = TRUE;
    assert(!PhpIsProcessTreeHierarchical() && memory(&root) == 100);
    assert(resident(&root) == 11);
    PhpDeselectHiddenProcessNodes();
    assert(child.Node.Selected && grand.Node.Selected);
    query.Node = NULL;
    assert(get_children(&query) == &all && query.NumberOfChildren == 5);
    PhCsGroupProcesses = TRUE;
    explorer.Node.Expanded = FALSE; root.Node.Selected = TRUE;
    PhpDeselectHiddenProcessNodes();
    assert(!child.Node.Selected && !grand.Node.Selected && other.Node.Selected);
    assert(root.Node.Selected); /* Explorer collapse must not hide other applications. */
    /* Repeat a flat -> grouped transition with an already initialized group. */
    PhCsGroupProcesses = FALSE; child.Node.Selected = TRUE;
    PhCsGroupProcesses = TRUE; PhpInitializeProcessNodeGrouping(&root);
    PhpDeselectHiddenProcessNodes();
    assert(!child.Node.Selected);

    PhCsGroupProcesses = FALSE; PhCsSortChildProcesses = TRUE;
    assert(PhpIsProcessTreeHierarchical() && get_children(&query) == NULL);
    assert(query.Children == (PPH_TREENEW_NODE *)top.Items && query.NumberOfChildren == 1);
    assert(PhpGetProcessNodeParent(&root) == &explorer && PhpGetProcessNodeChildren(&explorer) == &launched);
    PhCsSortChildProcesses = FALSE; ProcessTreeListSortOrder = NoSortOrder;
    assert(PhpIsProcessTreeHierarchical() && memory(&root) == 1300);
    ProcessTreeListSortOrder = AscendingSortOrder; PhCsGroupProcesses = TRUE;
    assert(get_children(&query) == &groupRoots); /* Root sorting cannot be gated by SortRootProcesses. */

    root.GroupCollapseInitialized = FALSE; root.Node.Expanded = TRUE;
    child.ProcessItem = &d;
    ProcessNodeGroupsDirty = TRUE; PhpRebuildProcessNodeGroups();
    assert(root.Node.Expanded); /* Equal names with different full paths. */
    assert(root.GroupChildren->Count == 0 && PhpGetProcessNodeParent(&child) == NULL);
    d.FileName = NULL;
    ProcessNodeGroupsDirty = TRUE; PhpRebuildProcessNodeGroups();
    PhpInitializeProcessNodeGrouping(&root);
    assert(!root.Node.Expanded); /* Access denied: fall back to related process names. */
    PhCsGroupProcesses = FALSE; root.GroupCollapseInitialized = FALSE; root.Node.Expanded = TRUE;
    PhpInitializeProcessNodeGrouping(&root);
    assert(root.Node.Expanded);

    flat[0] = &root.Node; flat[1] = &other.Node; flatCount = 2;
    child.Node.Index = 99; grand.Node.Index = 100;
    assert(middle_click_end(&root) == 0); /* Hidden stale indices cannot select another app. */
    flat[1] = &child.Node; flat[2] = &grand.Node; flat[3] = &other.Node; flatCount = 4;
    assert(middle_click_end(&root) == 2); /* Include all displayed descendants. */

    /* Remove the representative's child; its surviving child becomes an app root. */
    PhCsGroupProcesses = TRUE; child.ProcessItem = &b; d.FileName = L"C:\\Other\\app.exe";
    first.Count = 0; grand.Parent = NULL;
    allItems[1] = &grand; allItems[2] = &other; allItems[3] = &explorer; all.Count = 4;
    ProcessNodeGroupsDirty = TRUE; PhpRebuildProcessNodeGroups();
    assert(root.GroupChildren->Count == 0 && PhpGetProcessNodeParent(&grand) == NULL);
    assert(groupRoots.Count == 4 && memory(&root) == 100);
    /* A parent arriving after its child must adopt the child without duplicate rows. */
    allItems[4] = &child; all.Count = 5; first.Count = 1; grand.Parent = &child;
    PhClearList(child.GroupChildren); PhpUpdateProcessNodeGroup(&child);
    root.Node.Expanded = FALSE;
    assert(root.GroupChildren->Count == 1 && child.GroupChildren->Count == 1);
    assert(groupRoots.Count == 3 && memory(&root) == 1300);
    /* Adds while grouping is disabled must invalidate the cached application view. */
    PhCsGroupProcesses = FALSE;
    allItems[5] = &extra; all.Count = 6; rootChildren[1] = &extra; first.Count = 2;
    PhpUpdateProcessNodeGroup(&extra);
    assert(ProcessNodeGroupsDirty);
    PhCsGroupProcesses = TRUE; PhpRebuildProcessNodeGroups();
    assert(root.GroupChildren->Count == 2 && memory(&root) == 1500);
    puts("PASS: RAM layout migration preserves anchors/plugin order without duplicates; working set/commit, group totals/order, selection, identity and process lifecycle regressions");
    return 0;
}
"""


if __name__ == "__main__":
    compiler = shutil.which("cl.exe")
    if not compiler:
        raise SystemExit("Run from a Visual Studio x64 developer prompt (cl.exe required).")
    output = ROOT / "build/obj"
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="si-process-tree-", dir=output) as directory:
        target = pathlib.Path(directory)
        source = target / "grouping.c"
        source.write_text(harness(), encoding="utf-8")
        result = subprocess.run(
            [compiler, "/nologo", "/W3", "/WX", "/std:clatest", "/utf-8", str(source),
             f"/Fe:{target / 'grouping.exe'}", f"/Fo:{target / 'grouping.obj'}"],
            capture_output=True, text=True, errors="replace",
        )
        if result.returncode:
            raise SystemExit(result.stdout + result.stderr)
        subprocess.run([str(target / "grouping.exe")], check=True)
