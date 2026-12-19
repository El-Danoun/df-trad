"""Translates a list of terms with the local LLM, to prepare entries to review

For lone names (professions, titles, raw names missing from dfint). One line per term
as input (UTF-8 or game encoding), output is UTF-8 TSV "English<TAB>translation", to review before
putting it into langs/<lang>/dict_corrections.txt or extras.txt
Instructions: draft_terms section of langs/<lang>/prompts.txt ({context} gets replaced)

Usage: py tools/draft_terms.py <lang> <input.txt> <output.tsv> "<context>" [port]
       context: what the terms are, for example "dwarf titles and professions"
"""
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from tradlib import Lang, llm_chat  # noqa: E402


def read_lines(path):
    raw = Path(path).read_bytes()
    try:
        text = raw.decode("utf-8")
    except UnicodeDecodeError:
        text = raw.decode("cp437")
    return [line.strip() for line in text.splitlines() if line.strip()]


def main(argv):
    if len(argv) < 4:
        print(__doc__)
        return
    L = Lang(argv[0])
    src, dst, context = argv[1], argv[2], argv[3]
    port = int(argv[4]) if len(argv) > 4 else 8089
    system = L.prompt("draft_terms", context=context)
    terms = read_lines(src)
    with ThreadPoolExecutor(4) as ex:
        res = list(ex.map(lambda t: llm_chat(system, t, 60, port).strip().split("\n")[0].strip(' ."«»'), terms))
    with open(dst, "w", encoding="utf-8", newline="\n") as f:
        for t, tr in zip(terms, res):
            f.write(f"{t}\t{tr}\n")
    print(len(terms), "termes ->", dst)


if __name__ == "__main__":
    main(sys.argv[1:])
