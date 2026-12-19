"""Draft translation of DFHack texts with the local LLM, to review afterwards

Input: build/work/ui_sources.txt (tools/extract_ui.py)
Output: langs/<lang>/ui_draft.tsv (English<TAB>translation<TAB>source). Lines already
there are kept: a review done by hand is never overwritten
Instructions: draft_ui* sections of langs/<lang>/prompts.txt

Usage: py tools/draft_ui.py <lang> [port]
"""
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from tradlib import ROOT, Lang, llm_chat  # noqa: E402


def first_line(c):
    return c.strip().split("\n")[0].strip().strip("«»\"*").strip()


def ask(L, port, text, src):
    user = f"{L.prompt('draft_ui_file')} {src}\n{L.prompt('draft_ui_text')} {text}"
    if len(text.strip()) <= 20:
        user += "\n" + L.prompt("draft_ui_limit", n=len(text.strip()))
    c = first_line(llm_chat(L.prompt("draft_ui"), user, min(300, len(text) // 2 + 30), port))
    lead = text[: len(text) - len(text.lstrip(" "))]
    trail = text[len(text.rstrip(" ")):]
    c, core = c.strip(" "), text.strip(" ")
    if core.endswith(":") and not c.endswith(":"):
        c += ":"
    if not core.endswith(":") and c.endswith(":") and not core.endswith(("…", "...")):
        c = c.rstrip(":").rstrip()
    return lead + c + trail if c else ""


def max_len(en):
    # short labels: often fixed width, no longer than the English
    return len(en) if len(en) <= 20 else max(len(en) + 3, int(len(en) * 1.25))


def shorten(L, port, en, tr):
    limit = max_len(en)
    user = L.prompt("draft_ui_short_user", en_len=len(en), en=en, tr=tr, limit=limit)
    c = first_line(llm_chat(L.prompt("draft_ui_short"), user, 60, port))
    return c if c and len(c) < len(tr) else tr


def main(argv):
    if not argv:
        print(__doc__)
        return
    L = Lang(argv[0])
    port = int(argv[1]) if len(argv) > 1 else 8089
    src, dst = ROOT / "build" / "work" / "ui_sources.txt", L.src / "ui_draft.tsv"
    todo = [tuple(line.split("\t", 1)) for line in src.read_text(encoding="utf-8").splitlines() if "\t" in line]
    done = {}
    if dst.exists():
        for line in dst.read_text(encoding="utf-8").splitlines():
            p = line.split("\t")
            if len(p) >= 2 and not line.startswith("#") and p[1]:
                done[p[0]] = (p[1], p[2] if len(p) > 2 else "")
    rest = [(t, s) for t, s in todo if t not in done]
    with ThreadPoolExecutor(4) as ex:
        res = list(ex.map(lambda ts: ask(L, port, *ts), rest))
    for (t, s), tr in zip(rest, res):
        if tr and "\n" not in tr and "\t" not in tr:
            done[t] = (tr, s)
    # a second pass shortens medium texts that are too long for their room
    longs = [t for t, _ in rest if t in done and 20 < len(t) <= 60 and len(done[t][0].strip()) > max_len(t)]
    with ThreadPoolExecutor(4) as ex:
        res = list(ex.map(lambda t: shorten(L, port, t.strip(), done[t][0].strip()), longs))
    for t, tr in zip(longs, res):
        lead, trail = t[: len(t) - len(t.lstrip(" "))], t[len(t.rstrip(" ")):]
        done[t] = (lead + tr + trail, done[t][1])
    with open(dst, "w", encoding="utf-8", newline="\n") as f:
        f.write("# anglais\ttraduction\tsource\n")
        for t in sorted(done):
            f.write(f"{t}\t{done[t][0]}\t{done[t][1]}\n")
    print(f"{len(rest)} demandées, {len(longs)} raccourcies, {len(done)} au total -> {dst}")


if __name__ == "__main__":
    main(sys.argv[1:])
