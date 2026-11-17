"""Mark authored UI literals without translating runtime data or persistent keys.

Run with --write to apply, or without it to report pending call sites. This is a
source migration tool; translation catalogs are maintained separately.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]
TOKEN = re.compile(
    r"(?P<comment>//[^\n]*|/\*.*?\*/)|"
    r'(?P<string>(?:L|u8|u|U)?"(?:\\.|[^"\\])*")|'
    r"(?P<char>(?:L)?'(?:\\.|[^'\\])*')|"
    r"(?P<id>[A-Za-z_]\w*)|(?P<symbol>[^\s])",
    re.S,
)
# Only text arguments. Numeric IDs, class names, paths and identity fields are
# intentionally absent. Shared menu/column helpers localize their labels.
TEXT_ARGUMENTS = {
    "PhSetWindowText": {1}, "PhSetDialogItemText": {2},
    "SetWindowText": {1}, "SetWindowTextW": {1}, "SetDlgItemText": {2}, "SetDlgItemTextW": {2},
    "PhAddListViewItem": {2}, "PhSetListViewSubItem": {3},
    "ComboBox_AddString": {1}, "ComboBox_InsertString": {2},
    "ListBox_AddString": {1}, "ListBox_InsertString": {2},
    "PhCreateSearchControl": {2}, "PhSetSearchControlText": {1},
    "TaskDialog": {2, 3, 4},
}
UI_CONTEXTS = set(TEXT_ARGUMENTS) | {
    "PhCreateEMenuItem", "PhCreateEMenuItemCallback", "PhModifyEMenuItem",
    "PhShowMessage", "PhShowMessage2", "PhShowStatus", "PhShowContinueStatus",
    "PhShowConfirmMessage", "PhAddTreeNewColumn", "PhAddTreeNewColumnEx",
    "PhAddListViewColumn", "PhAddListViewColumnDpi",
}
TEXT_FIELDS = {
    "pszWindowTitle", "pszMainInstruction", "pszContent", "pszExpandedInformation",
    "pszFooter", "pszVerificationText", "pszCollapsedControlText",
    "pszExpandedControlText", "pszHeaderTitle", "pszHeaderSubTitle", "pszText",
}


def natural_text(literal: str) -> bool:
    # C escaped slashes/newlines are distinct: a real path slash is not UI prose.
    body = literal[2:-1]
    if re.search(r"https?://|\\\\|(?:\.exe|\.dll|\.sys|\.json|\.xml)\b|<[/a-z]|^\s*-", body, re.I):
        return False
    if re.search(r'[{,]\s*\\?"|^\.[A-Za-z0-9]{1,8}$|[a-z][A-Z]|_', body):
        return False
    if re.search(r"(?i)^\s*(?:SELECT\b.+\bFROM\b|UPDATE\b.+\bSET\b|INSERT\s+INTO\b|DELETE\s+FROM\b|NT AUTHORITY\\|cmd\s+/c\b|powershell\s+-)", body):
        return False
    body = re.sub(r"\\[nrtbfv0]", " ", body)
    body = re.sub(r"%[-+ #0-9.*hljztILw]*[a-zA-Z%]", "", body)
    return re.search(r"[A-Za-z]{2,}", body) is not None


def mark(source: str) -> tuple[str, int]:
    tokens = [m for m in TOKEN.finditer(source) if not m.group("comment")]
    # [opening delimiter, function (or None), current argument]
    stack: list[list] = []
    edits: list[tuple[int, int]] = []
    index = 0
    while index < len(tokens):
        token = tokens[index]
        text = token.group()
        if text in ("(", "[", "{"):
            function = tokens[index - 1].group() if text == "(" and index and tokens[index - 1].group("id") else None
            stack.append([text, function, 0])
        elif text in (")", "]", "}"):
            if stack:
                stack.pop()
        elif text == ",":
            if stack and stack[-1][0] == "(":
                stack[-1][2] += 1
        elif token.group("string") and text.startswith('L"'):
            end = index
            while end + 1 < len(tokens) and tokens[end + 1].group("string"):
                end += 1
            calls = [(frame[1], frame[2]) for frame in stack if frame[1]]
            eligible = False
            if calls and not any(name == "PhTranslate" for name, _ in calls):
                function, argument = calls[-1]
                eligible = argument in TEXT_ARGUMENTS.get(function, set())
                if function == "PhFormatString" and argument == 0:
                    eligible = any(name in UI_CONTEXTS for name, _ in calls[:-1])
                    # Sentence-like diagnostics / UI formats, excluding paths,
                    # protocol payloads and identifiers through natural_text.
                    eligible |= bool(re.search(r"[a-z][ :()][^\"\\]*[a-z]", text))
                if function == "PhInitFormatS" and argument == 1:
                    eligible = True
            if (index >= 4 and tokens[index - 1].group() == "=" and tokens[index - 2].group() in TEXT_FIELDS
                    and ((tokens[index - 3].group() == "." and tokens[index - 4].group("id"))
                         or (index >= 5 and tokens[index - 3].group() == ">" and
                             tokens[index - 4].group() == "-" and tokens[index - 5].group("id")))):
                eligible = True
            if eligible and natural_text(text):
                edits.append((token.start(), tokens[end].end()))
            index = end
        index += 1
    for start, end in reversed(edits):
        source = source[:start] + "PhTranslate(" + source[start:end] + ")" + source[end:]
    return source, len(edits)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--write", action="store_true")
    args = parser.parse_args()
    total = 0
    for folder in ("SystemInformer", "plugins", "tools/peview"):
        for path in sorted((ROOT / folder).rglob("*")):
            if path.suffix.lower() not in (".c", ".cpp") or any(part in ("obj", "bin") for part in path.parts):
                continue
            source = path.read_bytes().decode("utf-8-sig")
            updated, count = mark(source)
            if count:
                total += count
                if args.write:
                    newline = "\r\n" if b"\r\n" in path.read_bytes() else "\n"
                    path.write_bytes(updated.replace("\r\n", "\n").replace("\n", newline).encode("utf-8"))
                print(f"{path.relative_to(ROOT).as_posix()}: {count}")
    print(f"{'Marked' if args.write else 'Pending'} UI literals: {total}")


if __name__ == "__main__":
    main()
