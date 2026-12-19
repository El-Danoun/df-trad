"""DFHack interface texts (overlay, Lua windows) to translate, for every language

Scans DFHack's Lua scripts for displayed strings (label=, text=, title=, frame_title=,
desc=, tooltip=...) and adds the ones recorded in game (`trad ui save`, ui_manquants.txt file)
Writes build/work/ui_sources.txt: "text<TAB>source file", one line per text

Usage: py tools/extract_ui.py <DF folder> [ui_manquants.txt]
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
KEYS = r"(?:label|text|title|frame_title|desc|tooltip|caption|placeholder|on_label|off_label|key_label|hint|text_to_wrap)"
PAT = re.compile(KEYS + r"\s*=\s*(?:'((?:[^'\\\n]|\\.)*)'|\"((?:[^\"\\\n]|\\.)*)\")")


def worth(s):
    if len(s) < 2 or len(s) > 300 or re.search(r"[a-z]{2}", s) is None:
        return False
    if re.fullmatch(r"((Ctrl|Alt|Shift)\+\S+|DFHack)", s):  # keys
        return False
    if re.fullmatch(r"[a-z0-9_./-]+", s) or re.fullmatch(r"[\w./-]+\.(lua|png|txt|json)", s):  # tool, path
        return False
    if s.startswith(("http", "gui/", "dfhack.")):
        return False
    return re.search(r"%[sdq]|\.\.|\{\}", s) is None  # templates: translated in game if needed


def unesc(s):
    return s.replace("\\'", "'").replace('\\"', '"').replace("\\\\", "\\")


def main(argv):
    if not argv:
        print(__doc__)
        return
    hack = Path(argv[0]) / "hack"
    found = {}
    for f in list((hack / "lua").rglob("*.lua")) + list((hack / "scripts").rglob("*.lua")):
        rel = f.relative_to(hack).as_posix()
        if "/test" in rel or "devel/" in rel or "3rdparty" in rel:
            continue
        for m in PAT.finditer(f.read_text(encoding="utf-8", errors="replace")):
            s = unesc(m.group(1) if m.group(1) is not None else m.group(2))
            if worth(s):
                found.setdefault(s, rel)
    if len(argv) > 1 and Path(argv[1]).exists():
        for line in Path(argv[1]).read_bytes().decode("cp437").splitlines():
            if worth(line.strip()):
                found.setdefault(line.strip(), "jeu")
    out = ROOT / "build" / "work" / "ui_sources.txt"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("".join(f"{s}\t{src}\n" for s, src in sorted(found.items())), encoding="utf-8")
    print(len(found), "textes ->", out)


if __name__ == "__main__":
    main(sys.argv[1:])
