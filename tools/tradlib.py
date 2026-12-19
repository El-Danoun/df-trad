"""Shared tools: language folders, game encoding, TSV files, local LLM calls

Folders (relative to the repo root):
  langs/<code>/          language sources, written and reviewed by hand (UTF-8)
  build/sources/<code>/  downloaded files (dfint dictionaries)
  build/work/<code>/     intermediate files (scans done in game, lists)
  build/data/<code>/     data read by the plugin, in the game encoding
"""
import importlib.util
import json
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


class Lang:
    def __init__(self, code):
        self.code = code
        self.src = ROOT / "langs" / code
        if not self.src.is_dir():
            raise SystemExit(f"langue inconnue : {code} (pas de dossier {self.src})")
        self.sources = ROOT / "build" / "sources" / code
        self.work = ROOT / "build" / "work" / code
        self.data = ROOT / "build" / "data" / code
        for d in (self.sources, self.work, self.data):
            d.mkdir(parents=True, exist_ok=True)
        cfg = self.src / "config.json"
        self.config = json.loads(cfg.read_text(encoding="utf-8")) if cfg.exists() else {}
        self.charset = Charset(self.src / "glyphs.tsv")
        self._grammar = None
        self._prompts = None

    @property
    def grammar(self):
        """langs/<code>/grammar.py module: rules specific to the language (feminines, plurals...)"""
        if self._grammar is None:
            path = self.src / "grammar.py"
            if path.exists():
                spec = importlib.util.spec_from_file_location(f"grammar_{self.code}", path)
                self._grammar = importlib.util.module_from_spec(spec)
                spec.loader.exec_module(self._grammar)
            else:
                self._grammar = False
        return self._grammar or None

    def prompt(self, name, **fields):
        """[name] section of prompts.txt, {x} fields filled"""
        if self._prompts is None:
            self._prompts = read_prompts(self.src / "prompts.txt")
        text = self._prompts.get(name, "")
        for k, v in fields.items():
            text = text.replace("{" + k + "}", str(v))
        return text


class Charset:
    """CP437, plus the letters the language puts in free font slots (glyphs.tsv)"""

    FALLBACK = {"’": "'", "‘": "'", "“": '"', "”": '"', "…": "...", "–": "-", "—": "-",
                "\u202f": " ", "\u2009": " ", "\u00a0": " "}

    def __init__(self, glyphs_path):
        self.extra = {}
        if glyphs_path.exists():
            for line in glyphs_path.read_text(encoding="utf-8").splitlines():
                if not line or line.startswith("#"):
                    continue
                c = line.split("\t")
                if len(c) >= 2:
                    self.extra[c[1]] = int(c[0], 16)
        self.reverse = {v: k for k, v in self.extra.items()}

    def encode(self, s):
        out = bytearray()
        for ch in s:
            if ch in self.extra:
                out.append(self.extra[ch])
                continue
            ch = self.FALLBACK.get(ch, ch)
            try:
                out += ch.encode("cp437")
            except UnicodeEncodeError:
                import unicodedata
                plain = unicodedata.normalize("NFD", ch).encode("ascii", "ignore")
                if not plain:
                    raise
                out += plain
        return bytes(out)

    def decode(self, b):
        return "".join(self.reverse.get(x, bytes([x]).decode("cp437")) for x in b)

    def upper_first(self, b):
        """Capital on the first character, accents included (é -> É)"""
        return self.encode(self.decode(b[:1]).upper()) + b[1:] if b else b


def read_prompts(path):
    prompts, name = {}, None
    if not path.exists():
        return prompts
    for line in path.read_text(encoding="utf-8").splitlines():
        s = line.strip()
        if len(s) > 2 and s[0] == "[" and s[-1] == "]" and " " not in s:
            name = s[1:-1]
            prompts[name] = []
        elif name and not (line.startswith("#") and not prompts[name]):
            prompts[name].append(line)
    return {k: "\n".join(v).strip("\n") for k, v in prompts.items()}


def read_pairs(path, cols=2):
    """UTF-8 file "a<TAB>b...", empty lines and # skipped"""
    rows = []
    if not Path(path).exists():
        return rows
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        if not line.strip() or line.lstrip().startswith("#") or "\t" not in line:
            continue
        p = line.split("\t")
        rows.append((p + [""] * cols)[:max(cols, len(p))])
    return rows


def esc(b):
    return b.replace(b"\\", b"\\\\").replace(b"\t", b"\\t").replace(b"\n", b"\\n")


def unmojibake(s):
    """dfint CSVs store the game bytes read as cp1252 then written as UTF-8:
    each character goes back to its byte (cp1252, or latin-1 for the cp1252 holes)"""
    out = bytearray()
    for c in s:
        o = ord(c)
        if o < 0x80:
            out.append(o)
            continue
        try:
            out += c.encode("cp1252")
        except UnicodeEncodeError:
            if o >= 0x100:
                raise
            out.append(o)
    return bytes(out)


def llm_chat(system, user, max_tokens=300, port=8089, timeout=120):
    """An answer from the local llama-server (OpenAI API), or "" on failure"""
    body = json.dumps({"messages": [{"role": "system", "content": system}, {"role": "user", "content": user}],
                       "temperature": 0.1, "max_tokens": max_tokens}).encode()
    req = urllib.request.Request(f"http://127.0.0.1:{port}/v1/chat/completions", body,
                                 {"Content-Type": "application/json"})
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return json.load(r)["choices"][0]["message"]["content"]
    except (OSError, ValueError, KeyError):
        return ""
