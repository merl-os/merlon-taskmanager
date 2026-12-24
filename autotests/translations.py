#!/usr/bin/env python3
"""The translation is kept by hand: checks that nothing is missing from it nor left over."""
import pathlib
import re
import sys

root = pathlib.Path(__file__).resolve().parent.parent
string = r'"((?:[^"\\]|\\.)*)"'
call = re.compile(r"\bk?l?i18nc\(\s*" + string + r"\s*,\s*" + string)
used, wrong = set(), []
for file in sorted((root / "src").rglob("*")):
    if file.suffix not in {".cpp", ".h", ".qml"}:
        continue
    text = file.read_text()
    found = call.findall(text)
    used.update(found)
    if len(re.findall(r"\bk?l?i18n\w*\(", text)) != len(found):
        wrong.append(f"{file.relative_to(root)}: a call that is not i18nc(context, text)")
for file in sorted((root / "po").rglob("*.po")):
    entries = re.findall(r"^msgctxt " + string + r"\nmsgid " + string + r"\nmsgstr " + string + "$", file.read_text(), re.M)
    known = {(context, text) for context, text, _ in entries}
    name = file.relative_to(root)
    wrong += [f"{name}: missing: {context} | {text}" for context, text in sorted(used - known)]
    wrong += [f"{name}: not used: {context} | {text}" for context, text in sorted(known - used)]
    wrong += [f"{name}: twice: {text}" for text in {e[:2] for e in entries if [x[:2] for x in entries].count(e[:2]) > 1}]
    for _, text, translation in entries:
        if not translation or sorted(re.findall(r"%\d", text)) != sorted(re.findall(r"%\d", translation)):
            wrong.append(f"{name}: bad translation: {text}")
print("\n".join(wrong) or f"{len(used)} strings")
sys.exit(bool(wrong))
