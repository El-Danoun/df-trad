"""Draft translation of the DF language words (world names) with the local LLM

Each word goes out with all its forms (noun, adjective, verb, prefix), which clears up
ambiguities ("ace" = as, "ale" = bière). Two files, to review before use:
  langs/<lang>/words_draft.tsv  WORD, noun, gender (m/f), plural, adjective m, adjective f, forms
  langs/<lang>/verbs_draft.tsv  WORD, present, past participle, present participle, forms
Instructions: draft_words and draft_verbs sections of langs/<lang>/prompts.txt

Usage: py tools/draft_words.py <lang> <DF folder> [port]
"""
import json
import re
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from tradlib import Lang, llm_chat  # noqa: E402


def words(df_dir):
    src = (Path(df_dir) / "data" / "vanilla" / "vanilla_languages" / "objects" / "language_words.txt")
    text = src.read_text(encoding="cp437")
    for m in re.finditer(r"\[WORD:([^\]]+)\](.*?)(?=\[WORD:|\Z)", text, re.S):
        forms = [f"{t.group(1).lower()} {t.group(2).replace(':', ' / ')}"
                 for t in re.finditer(r"\[(NOUN|ADJ|VERB|PREFIX):([^\]]*)\]", m.group(2))]
        yield m.group(1), "; ".join(forms)


def ask_json(system, text, port, max_tokens):
    m = re.search(r"\{.*\}", llm_chat(system, text, max_tokens, port), re.S)
    try:
        return json.loads(m.group(0)) if m else {}
    except ValueError:
        return {}


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return
    L = Lang(argv[0])
    port = int(argv[2]) if len(argv) > 2 else 8089
    ws = list(words(argv[1]))
    with ThreadPoolExecutor(4) as ex:
        res = list(ex.map(lambda w: ask_json(L.prompt("draft_words"), f"{w[0]} : {w[1]}", port, 120), ws))
    with open(L.src / "words_draft.tsv", "w", encoding="utf-8", newline="\n") as f:
        f.write("# MOT\tnom\tgenre\tpluriel\tadj_m\tadj_f\tformes anglaises\n")
        for (w, forms), r in zip(ws, res):
            vals = [str(r.get(k, "") or "").strip() for k in ("noun", "gender", "plural", "adj_m", "adj_f")]
            f.write("\t".join([w] + vals + [forms]) + "\n")
    verbs = [(w, re.search(r"verb ([^;]+)", forms).group(1).strip()) for w, forms in ws if "verb " in forms]
    with ThreadPoolExecutor(4) as ex:
        res = list(ex.map(lambda v: ask_json(L.prompt("draft_verbs"), v[1], port, 80), verbs))
    with open(L.src / "verbs_draft.tsv", "w", encoding="utf-8", newline="\n") as f:
        f.write("# MOT\tprésent\tparticipe passé\tparticipe présent\tformes anglaises\n")
        for (w, forms), r in zip(verbs, res):
            vals = [str(r.get(k, "") or "").strip() for k in ("pres", "pp", "ppr")]
            f.write("\t".join([w] + vals + [forms]) + "\n")
    print(f"{len(ws)} words, {len(verbs)} verbs -> {L.src}")


if __name__ == "__main__":
    main(sys.argv[1:])
