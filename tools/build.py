"""Builds a language's data for the plugin (build/data/<lang>/)

Usage: py tools/build.py <lang> [step...]     (no step: all of them, in order)

Steps:
  interactions  powers and curses made up for each world (necromancers, ghouls, cults):
            every combination of the DF generators, with interactions.txt
            -> build/work/<lang>/interactions.tsv, merged into dict.tsv by the dict step
  static    glyphs.tsv and prompts.txt, copied as is
  dict      game dictionary: dfint + dict_corrections.txt                     -> dict.tsv
  rules     fix rules (rules.txt)                                             -> rules.tsv
  shorts    short forms of texts that overflow (shorts.txt)                   -> shorts.tsv
  order     item name ordering (order.txt)                                    -> order.tsv
  raws      raw names (creatures, materials, items...): dfint                 -> raws.tsv
  extras    raw names missing from dfint: extras.txt and composed names       -> extras.tsv
  words     words of the DF language (world names): words_draft.tsv...        -> words.tsv
  feminine  feminine professions (professions.txt, feminine.txt)             -> feminine.tsv
  ui        DFHack windows: ui_draft.tsv and ui_corrections.txt              -> ui.tsv
  glossary  glossary sent to the LLM with each sentence                       -> glossary.tsv

The dfint files come from tools/fetch_dfint.py. The LLM cache (llm_cache.tsv) is never
written here: it grows while playing
"""
import csv
import re
import shutil
import sys
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from tradlib import Lang, esc, read_pairs, unmojibake  # noqa: E402


def write_lines(path, lines, what):
    with open(path, "wb") as f:
        for line in lines:
            f.write(line + b"\n")
    print(f"  {len(lines)} {what} -> {path.relative_to(path.parents[3])}")


def need(path, hint):
    if not path.exists():
        raise SystemExit(f"fichier manquant : {path}\n  {hint}")
    return path


# ---- Steps -------------------------------------------------------------------------------

def step_static(L):
    for name in ("glyphs.tsv", "prompts.txt"):
        if (L.src / name).exists():
            shutil.copyfile(L.src / name, L.data / name)
            print(f"  {name} copié")


def step_dict(L):
    """dfint writes the game bytes directly (with its font slots): we keep them,
    apply dfint_byte_map (two dfint slots for the same letter) and the language
    fixes. Fixes also apply to the variants surrounded by spaces"""
    src = need(L.sources / "dfint_dictionary.csv", f"py tools/fetch_dfint.py {L.code}")
    cs, g = L.charset, L.grammar
    byte_map = {int(a, 16): int(b, 16) for a, b in L.config.get("dfint_byte_map", {}).items()}
    fixes = {en: tr for en, tr, *_ in read_pairs(L.src / "dict_corrections.txt")}
    core = {en.strip(): tr.strip() for en, tr in fixes.items() if en.strip()}
    lines, skipped = [], 0
    for en, tr in fixes.items():
        lines.append(esc(en.encode("cp437")) + b"\t" + esc(cs.encode(tr)))
    with open(src, encoding="utf-8", newline="") as f:
        for row in csv.reader(f):
            if len(row) < 2 or not row[0] or not row[1] or row[0] == row[1] or row[0] in fixes:
                skipped += 1
                continue
            try:
                en_b = row[0].encode("cp437")
                k = row[0].strip()
                if k in core:
                    lead, trail = row[0][:len(row[0]) - len(row[0].lstrip())], row[0][len(row[0].rstrip()):]
                    tr_b = cs.encode(lead + core[k] + trail)
                else:
                    tr_b = bytes(byte_map.get(x, x) for x in unmojibake(row[1]))
                    if g and hasattr(g, "clean_dfint"):
                        tr = cs.decode(tr_b)
                        tr2 = g.clean_dfint(row[0], tr)
                        if tr2 != tr:
                            tr_b = cs.encode(tr2)
            except UnicodeError:
                skipped += 1
                continue
            lines.append(esc(en_b) + b"\t" + esc(tr_b))
    print(f"  ({skipped} entrées dfint ignorées)")
    inter = L.work / "interactions.tsv"
    if inter.exists():  # after dfint: entries already there keep their translation
        known = {ln.split(b"\t", 1)[0] for ln in lines}
        lines += [ln for ln in inter.read_bytes().splitlines() if ln and ln.split(b"\t", 1)[0] not in known]
    write_lines(L.data / "dict.tsv", lines, "entrées")


def _pairs_file(L, src_name, dst_name, what):
    cs = L.charset
    lines = []
    for row in read_pairs(L.src / src_name):
        lines.append(b"\t".join(cs.encode(c) for c in row))
    write_lines(L.data / dst_name, lines, what)


def step_rules(L):
    _pairs_file(L, "rules.txt", "rules.tsv", "règles")


def step_shorts(L):
    _pairs_file(L, "shorts.txt", "shorts.tsv", "formes courtes")


def step_order(L):
    _pairs_file(L, "order.txt", "order.tsv", "entrées")


def _split_token(tok):
    tok = tok.strip()
    if not (tok.startswith("[") and tok.endswith("]")):
        return None, None
    parts = tok[1:-1].split(":")
    tag, args = parts[0], parts[1:]
    if tag == "DESCRIPTION":  # the text can contain ":"
        args = [":".join(args)]
    return tag, args


def step_raws(L):
    """dfint csv_objects: English token "[TAG:a:b]", context "CREATURE:TOAD", translated token
    Output: "context<TAB>TAG<TAB>args_en<TAB>args_translated", args split by \x1f"""
    src = need(L.sources / "dfint_objects.csv", f"py tools/fetch_dfint.py {L.code}")
    sep, lines, skipped = "\x1f", [], 0
    with open(src, encoding="utf-8", newline="") as f:
        for row in csv.reader(f):
            if len(row) < 3:
                skipped += 1
                continue
            tag, en = _split_token(row[0])
            try:
                tag_tr, tr = _split_token(unmojibake(row[2]).decode("cp437"))
            except UnicodeError:
                skipped += 1
                continue
            if not tag or tag != tag_tr or en == tr:
                skipped += 1
                continue
            try:
                lines.append("\t".join([row[1], tag, sep.join(en), sep.join(tr)]).encode("cp437"))
            except UnicodeEncodeError:
                skipped += 1
    print(f"  ({skipped} jetons ignorés)")
    write_lines(L.data / "raws.tsv", lines, "jetons")


EXTRA_RULES = ("plural", "young", "plant_from_seed", "plant_from_name", "plant_product")


def step_extras(L):
    """Raw names still in English in game. Needs two scans done in game (CONTRIBUTING.md):
    build/work/<lang>/raws_current.tsv (lua/raws_dump.lua, translated raws loaded) and DF's
    English raws (data/vanilla folder, to know what's still English)"""
    cs, g = L.charset, L.grammar
    hand = {en: tr for en, tr, *_ in read_pairs(L.src / "extras.txt")}
    current = L.work / "raws_current.tsv"
    composed, unresolved = {}, []
    if current.exists() and g and all(hasattr(g, f) for f in EXTRA_RULES):
        composed, unresolved = _compose_extras(L, hand, current)
    else:
        print("  (pas de relevé en jeu ou pas de règles de composition : seulement extras.txt)")
    allmap = dict(hand)
    allmap.update(composed)
    lines = [cs.encode(en + "\t" + tr) for en, tr in sorted(allmap.items()) if en != tr]
    print(f"  {len(hand)} faites main, {len(composed)} composées, {len(unresolved)} sans traduction")
    (L.work / "extras_missing.txt").write_text("".join("\t".join(u) + "\n" for u in unresolved), encoding="utf-8")
    write_lines(L.data / "extras.tsv", lines, "entrées")


def _english_raw_values(df_dir):
    """Token values of DF's English raws (data/vanilla)"""
    tok = re.compile(r"\[([A-Z_0-9]+)((?::[^\]]*)?)\]")
    en = set()
    for p in Path(df_dir, "data", "vanilla").rglob("*.txt"):
        for k, v in tok.findall(p.read_text(encoding="cp437", errors="replace")):
            en.update(v[1:].split(":"))
            if k == "DESCRIPTION":
                en.add(v[1:])
    return en


def _compose_extras(L, hand, current_path):
    g, cs = L.grammar, L.charset
    df_dir = L.config.get("df_dir") or str(Path(r"C:/Program Files (x86)/Steam/steamapps/common/Dwarf Fortress"))
    english = _english_raw_values(df_dir)
    translated = set()
    for line in (L.data / "raws.tsv").read_bytes().splitlines():
        p = line.decode("cp437").split("\t")
        if len(p) == 4:
            translated.update(p[3].split("\x1f"))
    # The scan is done with extras.tsv already applied: a value coming from it still counts as
    # missing (its English), otherwise a second build would lose the composed names
    previous = {}
    if (L.data / "extras.tsv").exists():
        for line in (L.data / "extras.tsv").read_bytes().splitlines():
            p = cs.decode(line).split("\t")
            if len(p) == 2 and p[0] not in hand:
                previous[p[1]] = p[0]
    cur = defaultdict(list)
    missing = []
    for line in current_path.read_bytes().splitlines():
        k, i, f, v = cs.decode(line).split("\t", 3)
        v = previous.get(v, v)
        cur[(k, i, f)].append(v)
        if v in english and v not in translated and re.search("[a-z]{2}", v) and v != "n/a":
            missing.append((k, i, f, v))
    miss_vals = {m[3] for m in missing}
    out, unresolved = {}, []

    def plural_base(v):
        for cut, add in (("ies", "y"), ("es", ""), ("s", "")):
            if v.endswith(cut) and v[:-len(cut)] + add in hand:
                return v[:-len(cut)] + add
        return None

    def tr_of(k, i, f):
        for v in cur.get((k, i, f), []):
            if v not in miss_vals:
                return v
            if v in hand:
                return hand[v]
            if v in out:
                return out[v]
            b = plural_base(v)
            if b:
                return g.plural(hand[b])
        return None

    def plant_name(i):
        for s in cur.get(("PLANT", i, "seed_singular"), []):
            if s not in miss_vals and g.plant_from_seed(s):
                return g.plant_from_seed(s)
        n = tr_of("PLANT", i, "name")
        return g.plant_from_name(n) if n else None

    seen = set()
    for k, i, f, v in missing:
        if v in hand or v in out or v in seen:
            continue
        seen.add(v)
        tr = None
        b = plural_base(v)
        if b:
            tr = g.plural(hand[b])
        elif k == "CREATURE" and re.match(r"(caste_)?child[01]$", f):
            pre = "caste_" if f.startswith("caste_") else ""
            num = f[-1]
            c0 = tr_of(k, i, pre + "child0")
            if num == "1" and c0 and c0 not in miss_vals:
                tr = g.plural(c0)
            else:
                n = tr_of(k, i, pre + "name" + num) or tr_of(k, i, "name" + num)
                if n:
                    tr = g.young(n, num == "1")
        elif k == "PLANT":
            base = plant_name(i)
            if base:
                tr = g.plant_product(v, f, base)
        if tr:
            out[v] = tr
        elif k != "ITEM" or not i.startswith("ENT"):  # instruments made up at world creation
            unresolved.append((k, i, f, v))
    return out, unresolved


WORD_COLS = ["noun", "plural", "adj_m", "adj_f", "gender", "pres", "pp", "ppr"]


def _clean_word(v):
    v = v.strip().strip("«»\"").strip()
    if not v or len(v) > 30 or re.search(r"[^\w' -]", v) or re.search(r"\d|_", v):
        return ""
    return v.lower().replace(" ", "-")


def step_words(L):
    """Output: WORD, noun, plural, adj_m, adj_f, gender, pres, pp, ppr (empty: English form kept)
    Read by lua/world_words.lua (word forms) and by the language grammar (agreement)"""
    cs, g = L.charset, L.grammar
    words = {}
    for p in read_pairs(L.src / "words_draft.tsv", 7):
        words[p[0]] = {"noun": _clean_word(p[1]), "gender": p[2].strip(), "plural": _clean_word(p[3]),
                       "adj_m": _clean_word(p[4]), "adj_f": _clean_word(p[5])}
    for p in read_pairs(L.src / "verbs_draft.tsv", 4):
        words.setdefault(p[0], {}).update({"pres": _clean_word(p[1]), "pp": _clean_word(p[2]), "ppr": _clean_word(p[3])})
    for p in read_pairs(L.src / "words_corrections.txt", 3):
        if p[1] in WORD_COLS:
            words.setdefault(p[0], {})[p[1]] = p[2].strip() if p[1] == "gender" else _clean_word(p[2])
    lines = []
    for tok in sorted(words):
        w = words[tok]
        if g and hasattr(g, "word_defaults"):
            w = g.word_defaults(w)
        vals = [w.get(c, "") or "" for c in WORD_COLS]
        if not any(vals):
            continue
        try:
            lines.append(b"\t".join([cs.encode(tok)] + [cs.encode(v) for v in vals]))
        except UnicodeError:
            pass
    write_lines(L.data / "words.tsv", lines, "mots")


def step_feminine(L):
    cs, g = L.charset, L.grammar
    manual = {m: f for m, f, *_ in read_pairs(L.src / "feminine.txt")}
    lines = []
    src = L.src / "professions.txt"
    if g and hasattr(g, "feminize") and src.exists():
        for line in src.read_text(encoding="utf-8").splitlines():
            m = line.strip()
            if not m or (hasattr(g, "is_plural") and g.is_plural(m) and m not in manual):
                continue
            f = manual.get(m) or g.feminize(m)
            if f != m:
                lines.append(cs.encode(m) + b"\t" + cs.encode(f))
    for m, f in manual.items():
        lines.append(cs.encode(m) + b"\t" + cs.encode(f))
    write_lines(L.data / "feminine.tsv", lines, "formes féminines")


def step_ui(L):
    """Reviewed draft (ui_draft.tsv: English, translation, source) + fixes that win
    Texts the game dictionary already knows keep the game translation"""
    cs = L.charset
    d = {p[0]: p[1] for p in read_pairs(L.src / "ui_draft.tsv")}
    game = set()
    if (L.data / "dict.tsv").exists():
        game = {line.split(b"\t", 1)[0] for line in (L.data / "dict.tsv").read_bytes().splitlines()}
    for en in list(d):
        try:
            if cs.encode(en) in game:
                del d[en]
        except (UnicodeError, ValueError):
            pass
    for en, tr in list(d.items()):
        # edge punctuation lost by the model (": Same color")
        lead = en[: len(en) - len(en.lstrip(" :;,-([+"))]
        if lead.strip() and not tr.lstrip(" ").startswith(lead.strip()):
            d[en] = tr = lead + tr.lstrip(" ")
        # original case on the first letter
        e, t = en.lstrip(" :;,-([+"), tr.lstrip(" :;,-([+")
        if e and t and e[0].islower() and t[0].isupper() and not t[:2].isupper():
            i = len(tr) - len(t)
            d[en] = tr[:i] + t[0].lower() + t[1:]
    for en in list(d):  # DFHack keys and name: never translated
        if re.fullmatch(r"\s*((Ctrl|Alt|Shift)\+\S+|DFHack|[A-Z][a-z]?\+\S+)\s*", en):
            del d[en]
    d.update({p[0]: p[1] for p in read_pairs(L.src / "ui_corrections.txt")})
    lines, bad = [], 0
    for en, tr in sorted(d.items()):
        if not tr or tr == en:
            continue
        try:
            lines.append(cs.encode(en) + b"\t" + cs.encode(tr))
        except (UnicodeError, ValueError):
            bad += 1
    if bad:
        print(f"  ({bad} textes ignorés : caractères absents du codage)")
    write_lines(L.data / "ui.tsv", lines, "textes")


GLOSS_KINDS = {"NAME", "BP", "CASTE_NAME", "STATE_NAME", "STATE_NAME_ADJ", "STATE_ADJ", "TISSUE_NAME", "ADJ",
               "NAME_PLURAL", "GENERAL_CHILD_NAME", "TLCM_NOUN", "SEED", "GROWTH_NAME", "IS_GEM",
               "PROFESSION_NAME", "ATTACK_VERB", "MEAT_NAME", "INDIVIDUAL_NAME"}


def step_glossary(L):
    """English (lowercase) -> translation glossary, UTF-8: names from the translated raws (not the
    general dictionary, its lone words have no context), glossary.txt wins"""
    cs = L.charset
    d = {}

    def add(en, tr):
        en, tr = en.strip(), tr.strip()
        if len(en) < 3 or not tr or en == tr or re.match(r"^[A-Z0-9_:]+$", en) or "*" in tr or "[" in en:
            return
        d.setdefault(en.lower(), tr)

    for line in need(L.data / "raws.tsv", "étape raws d'abord").read_bytes().splitlines():
        p = cs.decode(line).split("\t")
        if len(p) == 4 and p[1] in GLOSS_KINDS:
            en, tr = p[2].split("\x1f"), p[3].split("\x1f")
            if len(en) == len(tr):
                for a, b in zip(en, tr):
                    add(a, b)
    for en, tr, *_ in read_pairs(L.src / "glossary.txt"):
        d[en.strip().lower()] = tr.strip()
    if (L.data / "extras.tsv").exists():
        for line in (L.data / "extras.tsv").read_bytes().splitlines():
            p = cs.decode(line).split("\t")
            if len(p) == 2:
                add(p[0], p[1])
    with open(L.data / "glossary.tsv", "w", encoding="utf-8", newline="\n") as f:
        for k, v in sorted(d.items()):
            if "\t" not in k + v and "\n" not in v:
                f.write(k + "\t" + v + "\n")
    print(f"  {len(d)} termes -> build/data/{L.code}/glossary.tsv")


def _df_dir(L):
    return L.config.get("df_dir") or str(Path(r"C:/Program Files (x86)/Steam/steamapps/common/Dwarf Fortress"))


def _lua_tables(text):
    """Lua tables of the generators: name -> raw content between braces (nested braces)"""
    out = {}
    for m in re.finditer(r"^(\w+)\s*=\s*\{", text, re.M):
        depth, i = 1, m.end()
        while depth and i < len(text):
            depth += {"{": 1, "}": -1}.get(text[i], 0)
            i += 1
        out[m.group(1)] = text[m.end():i - 1]
    return out


def step_interactions(L):
    """DF generators build "adjective noun" ("sunless ghoul", "priest of fear") at random
    for each world: we build every combination, in both languages"""
    g = L.grammar
    if not g or not hasattr(g, "interaction_name"):
        print("  (pas de interaction_name dans grammar.py : étape sautée)")
        return
    gen = Path(_df_dir(L), "data", "vanilla", "vanilla_procedural", "scripts", "generators", "interactions")
    tables = {}
    for p in sorted(gen.glob("*.lua")):
        tables.update(_lua_tables(p.read_text(encoding="utf-8", errors="replace")))
    nouns, mods = {}, {}  # English -> English plural, English -> put after the noun?
    for name, body in tables.items():
        if name.endswith("_nouns"):
            for a, b in re.findall(r'\{\s*"([^"]+)"\s*,\s*"([^"]+)"\s*\}', body):
                nouns[a] = b
        elif name.endswith(("_adjectives", "_adjs")) and "adj=" not in body:
            for a in re.findall(r'"([^"]+)"', body):
                mods[a] = False
        elif name == "mythical_names":
            for a in re.findall(r'"([^"]+)"', body):
                nouns[a] = a + "s"
        elif name == "mythical_adjectives":
            for a, after in re.findall(r'adj="([^"]+)",adj_after=(\w+)', body):
                mods[a] = after == "true"
    voc = {"N": {}, "A": {}, "C": {}, "F": {}}
    for row in read_pairs(L.src / "interactions.txt", cols=4):
        if row[0] in voc:
            voc[row[0]][row[1]] = row[2:]
    missing = sorted({w for w in nouns if w not in voc["N"]} |
                     {w for w in mods if w not in voc["A"] and w not in voc["C"]})
    cs, pairs = L.charset, {}

    def add(en, fr):
        for e, f in ((en, fr), (en[:1].upper() + en[1:], fr[:1].upper() + fr[1:])):
            pairs.setdefault(e, f)

    for en, (fr, *_) in voc["F"].items():
        add(en, fr)
    for n, n_pl in nouns.items():
        if n not in voc["N"]:
            continue
        fr_n, gender = voc["N"][n][0], voc["N"][n][1]
        for m, after in mods.items():
            kind = "A" if m in voc["A"] else "C" if m in voc["C"] else None
            if not kind:
                continue
            fr_m = voc[kind][m][0]
            sing = g.interaction_name(fr_n, gender, fr_m, kind, False)
            plur = g.interaction_name(fr_n, gender, fr_m, kind, True)
            en_s, en_p = (f"{n} {m}", f"{n_pl} {m}") if after else (f"{m} {n}", f"{m} {n_pl}")
            add(en_s, sing)
            add(en_p, plur)
            add("Raised " + en_s, g.interaction_raised(sing, gender))
            add("Raise " + en_s, g.interaction_raise(plur))
    lines = []
    for en, fr in pairs.items():
        try:
            lines.append(esc(en.encode("cp437")) + b"\t" + esc(cs.encode(fr)))
        except UnicodeError:
            pass
    L.work.mkdir(parents=True, exist_ok=True)
    (L.work / "interactions_missing.txt").write_text("\n".join(missing) + "\n", encoding="utf-8")
    if missing:
        print(f"  {len(missing)} mots sans traduction -> {L.work / 'interactions_missing.txt'}")
    write_lines(L.work / "interactions.tsv", lines, "noms composés")


STEPS = {"interactions": step_interactions, "static": step_static, "dict": step_dict, "rules": step_rules, "shorts": step_shorts,
         "order": step_order, "raws": step_raws, "extras": step_extras, "words": step_words,
         "feminine": step_feminine, "ui": step_ui, "glossary": step_glossary}


def main(argv):
    if not argv or argv[0] in ("-h", "--help"):
        print(__doc__)
        return
    L = Lang(argv[0])
    steps = argv[1:] or list(STEPS)
    for s in steps:
        if s not in STEPS:
            raise SystemExit(f"étape inconnue : {s} (voir py tools/build.py --help)")
        print(f"[{L.code}] {s}")
        STEPS[s](L)


if __name__ == "__main__":
    main(sys.argv[1:])
