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
        rf"\n(?:static |FORCEINLINE )?(?:VOID|BOOLEAN) {name}\([^;]*?\n    \)\n\{{",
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
#include <stdio.h>
#include <stdlib.h>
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
typedef void VOID, *PVOID;
typedef int BOOLEAN;
typedef unsigned long ULONG, *PULONG;
typedef uint64_t ULONG64, *PULONG64;
typedef uintptr_t ULONG_PTR, *PULONG_PTR;
typedef size_t SIZE_T;
typedef float FLOAT, *PFLOAT;
typedef const wchar_t *PPH_STRING;
typedef struct { ULONG Count; PVOID *Items; } PH_LIST, *PPH_LIST;
typedef struct { BOOLEAN Expanded, Selected; ULONG Index, Level; } PH_TREENEW_NODE, *PPH_TREENEW_NODE;
typedef struct {
    PPH_STRING FileName, ProcessName;
    FLOAT CpuUsage;
    struct { ULONG_PTR PagefileUsage; } VmCounters;
} PH_PROCESS_ITEM, *PPH_PROCESS_ITEM;
typedef struct _NODE {
    PH_TREENEW_NODE Node;
    PPH_PROCESS_ITEM ProcessItem;
    PH_LIST *Children;
    struct _NODE *Parent;
    BOOLEAN GroupCollapseInitialized;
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
static PPH_LIST ProcessNodeList, ProcessNodeRootList;
static PVOID ProcessTreeListHandle;
enum { PHPRTLC_PID = 1, TreeNewSelectionChanged };
static BOOLEAN PhIsNullOrEmptyString(PPH_STRING s) { return !s || !*s; }
static BOOLEAN PhEqualString(PPH_STRING a, PPH_STRING b, BOOLEAN ignoreCase) { (void)ignoreCase; return _wcsicmp(a, b) == 0; }
static VOID PhRaiseStatus(int status) { (void)status; abort(); }
static VOID PhpProcessTreeNewCallback(PVOID a, int b, PVOID c, PVOID d, PVOID e) { (void)a; (void)b; (void)c; (void)d; (void)e; }
"""


def harness():
    helpers = "\n".join(function(name) for name in (
        "PhpInitializeProcessNodeGrouping", "PhpIsProcessTreeHierarchical",
        "PhpShouldAggregateProcessNode", "PhpDeselectHiddenProcessNodes",
        "PhpAccumulateField", "PhpAggregateField", "PhAggregateProcessFieldIfNeeded",
    ))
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
int main(void) {
    PH_PROCESS_ITEM a = {L"C:\\Apps\\app.exe", L"app.exe", .01f, {100}};
    PH_PROCESS_ITEM b = {L"C:\\Apps\\APP.exe", L"app.exe", .50f, {1000}};
    PH_PROCESS_ITEM c = {L"C:\\Apps\\app.exe", L"app.exe", .10f, {200}};
    PH_PROCESS_ITEM d = {L"C:\\Other\\app.exe", L"app.exe", .20f, {500}};
    PH_LIST empty = {0, NULL};
    PH_PROCESS_NODE root = {{TRUE, FALSE, 0, 0}, &a, &empty, NULL, FALSE};
    PH_PROCESS_NODE child = {{TRUE, TRUE, 1, 1}, &b, &empty, &root, FALSE};
    PH_PROCESS_NODE grand = {{TRUE, TRUE, 2, 2}, &c, &empty, &child, FALSE};
    PH_PROCESS_NODE other = {{TRUE, TRUE, 3, 0}, &d, &empty, NULL, FALSE};
    PVOID rootChildren[] = {&child}, childChildren[] = {&grand};
    PH_LIST first = {1, rootChildren}, second = {1, childChildren};
    PVOID allItems[] = {&root, &child, &grand, &other}, roots[] = {&root, &other};
    PH_LIST all = {4, allItems}, top = {2, roots};
    PH_TREENEW_GET_CHILDREN query = {0};
    root.Children = &first; child.Children = &second;
    ProcessNodeList = &all; ProcessNodeRootList = &top;
    ProcessTreeListSortOrder = DescendingSortOrder;
    PhCsGroupProcesses = TRUE;

    PhpInitializeProcessNodeGrouping(&root);
    PhpInitializeProcessNodeGrouping(&child);
    assert(!root.Node.Expanded && !child.Node.Expanded);
    root.Node.Expanded = TRUE;
    PhpInitializeProcessNodeGrouping(&root);
    assert(root.Node.Expanded); /* Respect manual expansion as more children arrive. */
    root.Node.Expanded = FALSE;
    assert(fabsf(cpu(&root) - .61f) < .0001f && memory(&root) == 1300);
    assert(cpu(&root) > cpu(&other) && memory(&root) > memory(&other));
    root.Node.Expanded = TRUE;
    assert(fabsf(cpu(&root) - .01f) < .0001f && memory(&root) == 100);
    root.Node.Expanded = FALSE;
    assert(get_children(&query) == &top && query.NumberOfChildren == 2);
    query.Node = &root.Node;
    assert(get_children(&query) == &first && query.NumberOfChildren == 1);

    PhCsGroupProcesses = FALSE; PhCsPropagateCpuUsage = TRUE;
    assert(!PhpIsProcessTreeHierarchical() && memory(&root) == 100);
    PhpDeselectHiddenProcessNodes();
    assert(child.Node.Selected && grand.Node.Selected);
    query.Node = NULL;
    assert(get_children(&query) == &all && query.NumberOfChildren == 4);
    PhCsGroupProcesses = TRUE;
    PhpDeselectHiddenProcessNodes();
    assert(!child.Node.Selected && !grand.Node.Selected && other.Node.Selected);
    /* Repeat a flat -> grouped transition with an already initialized group. */
    PhCsGroupProcesses = FALSE; child.Node.Selected = TRUE;
    PhCsGroupProcesses = TRUE; PhpInitializeProcessNodeGrouping(&root);
    PhpDeselectHiddenProcessNodes();
    assert(!child.Node.Selected);

    PhCsGroupProcesses = FALSE; PhCsSortChildProcesses = TRUE;
    assert(PhpIsProcessTreeHierarchical() && get_children(&query) == NULL);
    assert(query.Children == (PPH_TREENEW_NODE *)top.Items && query.NumberOfChildren == 2);
    PhCsSortChildProcesses = FALSE; ProcessTreeListSortOrder = NoSortOrder;
    assert(PhpIsProcessTreeHierarchical() && memory(&root) == 1300);
    ProcessTreeListSortOrder = AscendingSortOrder; PhCsGroupProcesses = TRUE;
    assert(get_children(&query) == &top); /* Root sorting cannot be gated by SortRootProcesses. */

    root.GroupCollapseInitialized = FALSE; root.Node.Expanded = TRUE;
    child.ProcessItem = &d;
    PhpInitializeProcessNodeGrouping(&root);
    assert(root.Node.Expanded); /* Equal names with different full paths. */
    d.FileName = NULL;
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
    puts("PASS: collapse, manual expansion, CPU/RAM totals, hierarchy, flat fallback, legacy settings, identity, selection, middle-click");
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
