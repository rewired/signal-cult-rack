"""Catch new panel control classes outside the Shared Kit during assemble.py check."""
from collections import Counter
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
KIT = ROOT / 'shared/kit'
# This check covers common C++ widget declarations. Custom drawing and event
# regions in existing widgets still require the panel review described in the kit.
DECL = re.compile(
    r'\b(?:class|struct)\s+(\w+)\s*(?:final\s*)?:\s*(?:::)?(?!:)[^{;]*?\{'
)
BASE = re.compile(r'\b(?:ui::Button|app::(?:Switch|Knob)|widget::OpaqueWidget|'
                  r'ParamWidget|SvgSwitch|LEDButton|Switch|Button|Knob)\b')
NAME = re.compile(r'(?:Button|Pad|Selector|Dropdown|Toggle|Switch)$', re.I)
SKIP = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"', re.S)


def declarations(code):
    for match in DECL.finditer(SKIP.sub(' ', code)):
        name = match[1]
        bases = match[0].split(':', 1)[1]
        if BASE.search(bases) or NAME.search(name):
            if not re.search(r'\bsc::ui::(?:PanelActionButton|PanelButton)\b', bases):
                yield name


def inventory():
    found = Counter()
    for part in ('audio', 'video', 'link', 'patchport'):
        for src in (ROOT / part / 'src').rglob('*'):
            if src.suffix not in ('.h', '.hpp', '.inc', '.cpp', '.cc', '.cxx'):
                continue
            for name in declarations(src.read_text('utf-8', errors='replace')):
                found[f'{src.relative_to(ROOT).as_posix()} {name}'] += 1
    return found


def check():
    known = Counter(line for line in (KIT / 'guidelines/existing-controls.txt').read_text('utf-8').splitlines()
                    if line and not line.startswith('#'))
    unexpected = inventory() - known
    if unexpected:
        raise SystemExit('New local panel controls need Shared Kit review. See '
                         'shared/kit/guidelines/PANEL-CONTROLS.md\n' + '\n'.join(sorted(unexpected)))


if __name__ == '__main__':
    check()
