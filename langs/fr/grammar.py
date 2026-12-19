"""French specific rules, called by tools/build.py

Every function is optional: another language only writes the ones it needs
  clean_dfint(en, tr)            touches up a dfint dictionary entry
  feminize(phrase)               feminine form of a profession or a title
  plural(phrase)                 plural of a translated noun
  young, plant_from_seed, plant_from_name, plant_product
                                 raw names missing from dfint, built from the translated names
  is_plural(word)                plural (no need to look for a feminine)
  guess_gender(noun)             gender of a noun ("m" or "f")
  word_defaults(word)            forms deduced for a DF language word (plural, feminine)
  interaction_name, interaction_raised, interaction_raise
                                 powers and curses made up for each world
"""
import re

# ---- Dictionary --------------------------------------------------------------------------

ARTICLE = re.compile(r"^(\s*)(?:[Ll]es |[Ll]a |[Ll]e |[Ll]'|[Dd]es |[Dd]u |[Uu]ne? )(?=\w)")


def clean_dfint(en, tr):
    """ "Bones" -> "Des os": on a single English word, the article added by machine
    translation is removed ("Os"), English case kept"""
    if len(en.split()) != 1 or not en.strip().isalpha():
        return tr
    m = ARTICLE.match(tr)
    if not m:
        return tr
    rest = tr[m.end():]
    if en.strip()[:1].isupper() and rest:
        rest = rest[0].upper() + rest[1:]
    return m.group(1) + rest


# ---- Feminine professions ----------------------------------------------------------------

IRREG = {
    'maçon': 'maçonne', 'baron': 'baronne', 'comte': 'comtesse', 'vicomte': 'vicomtesse', 'duc': 'duchesse',
    'archiduc': 'archiduchesse', 'roi': 'reine', 'prince': 'princesse', 'abbé': 'abbesse', 'chef': 'cheffe',
    'empereur': 'impératrice', 'dieu': 'déesse', 'héros': 'héroïne', 'compagnon': 'compagne',
    'seigneur': 'dame', 'sire': 'dame', 'maître': 'maîtresse', 'paysan': 'paysanne', 'patriarche': 'matriarche',
    'pasteur': 'pasteure', 'docteur': 'docteure', 'prêtre': 'prêtresse', 'grand prêtre': 'grande prêtresse',
    'consort': 'consort', 'bourreau': 'bourrelle', 'chevalier': 'chevalière', 'champion': 'championne',
    'gardien': 'gardienne', 'chirurgien': 'chirurgienne', 'veneur': 'veneuse', 'tanneur': 'tanneuse',
    'ambassadeur': 'ambassadrice', 'serviteur': 'servante', 'vieux': 'vieille', 'nain': 'naine',
    'fou': 'folle', 'mou': 'molle', 'beau': 'belle', 'nouveau': 'nouvelle', 'grand': 'grande',
    'haut': 'haute', 'royal': 'royale', 'sacré': 'sacrée', 'saint': 'sainte', 'premier': 'première',
    'second': 'seconde', 'apprenti': 'apprentie', 'élu': 'élue', 'juge': 'juge', 'marquis': 'marquise',
    'lieutenant': 'lieutenante', 'sergent': 'sergente', 'commandant': 'commandante', 'capitaine': 'capitaine',
    'général': 'générale', 'amiral': 'amirale', 'maréchal': 'maréchale', 'vassal': 'vassale', 'loyal': 'loyale',
    'bon': 'bonne', 'fils': 'fille', 'frère': 'sœur', 'oncle': 'tante', 'neveu': 'nièce', 'époux': 'épouse',
    'mari': 'épouse', 'homme': 'femme', 'garçon': 'fille', 'moine': 'moniale', 'devin': 'devineresse',
    'chasseur': 'chasseuse', 'pêcheur': 'pêcheuse', 'médecin': 'médecin', 'bijoutier': 'bijoutière',
    'gouverneur': 'gouverneure', 'professeur': 'professeure', 'auteur': 'autrice', 'sauveur': 'salvatrice',
    'enchanteur': 'enchanteresse', 'vainqueur': 'vainqueure', 'défenseur': 'défenseuse', 'mage': 'mage',
}
STOP = {'de', 'des', 'du', "d'", 'en', 'à', 'au', 'aux', 'la', 'le', 'les', "l'", 'et', 'pour', 'sur'}
SUFFIXES = (('ateur', 'atrice'), ('cteur', 'ctrice'), ('eur', 'euse'), ('ier', 'ière'), ('er', 'ère'),
            ('ien', 'ienne'), ('on', 'onne'), ('el', 'elle'), ('et', 'ette'), ('if', 'ive'),
            ('eux', 'euse'), ('é', 'ée'), ('ant', 'ante'), ('ent', 'ente'), ('ain', 'aine'), ('in', 'ine'),
            ('an', 'ane'), ('ais', 'aise'), ('ois', 'oise'), ('al', 'ale'), ('ard', 'arde'), ('and', 'ande'),
            ('ot', 'otte'), ('u', 'ue'), ('i', 'ie'))


def _fem_word(w):
    lw = w.lower()
    if lw in IRREG:
        return IRREG[lw]
    for suf, rep in SUFFIXES:
        if lw.endswith(suf):
            return w[:len(w) - len(suf)] + rep
    return w


def feminize(phrase):
    """ "menuisier" -> "menuisière", complements ("de la milice") stay as they are,
    each part of a compound word is agreed ("nain-épéiste" -> "naine-épéiste")"""
    if phrase in IRREG:
        return IRREG[phrase]
    out, stop = [], False
    for i, w in enumerate(phrase.split(' ')):
        if w.lower() in STOP or w.startswith(("d'", "l'")):
            stop = True
        if stop:
            out.append(w)
        elif '-' in w and i == 0:
            out.append('-'.join(_fem_word(p) for p in w.split('-')))
        else:
            out.append(_fem_word(w))
    return ' '.join(out)


def is_plural(word):
    """Plurals don't need a feminine (the profession list has them too)"""
    return word.endswith(('s', 'x')) and not word.endswith(('os', 'is', 'ux'))


# ---- Raw names missing from dfint --------------------------------------------------------

def _de(x):
    return ("d'" if re.match(r'[aeiouyhàâéèêëîïôûü]', x, re.I) else 'de ') + x


SPLIT = re.compile(r" (?=(?:de |d'|du |des |à |en ))")


def _plural_word(w):
    if w in ('bleu', 'pneu'):
        return w + 's'
    if re.search(r'[sxz]$', w):
        return w
    if re.search(r'(eau|au|eu)$', w):
        return w + 'x'
    if w.endswith('al') and w not in ('bal', 'chacal', 'festival', 'carnaval'):
        return w[:-2] + 'aux'
    return w + 's'


def plural(phrase):
    """Plural of the noun and its adjectives, not the complements ("peau de crapaud" -> "peaux de crapaud")"""
    parts = SPLIT.split(phrase, 1)
    head = ' '.join('jeunes' if w == 'jeune' else _plural_word(w) for w in parts[0].split(' '))
    return head + (' ' + parts[1] if len(parts) > 1 else '')


PARTS = {'bark': 'écorce', 'leaf': 'feuille', 'cone': 'cône', 'shell': 'coquille', 'peel': 'peau',
         'skin': 'pelure', 'hull': 'bogue', 'rind': 'écorce', 'husk': 'balle', 'bean': 'grain'}


def young(name, plural_form):
    """Young of a creature with no name for its young ("jeune crapaud")"""
    return ('jeunes ' if plural_form else 'jeune ') + name


def plant_from_seed(seed):
    """Plant name from its translated seed ("graines de fraisier"), or None"""
    m = re.match(r"^grains? (?:de |d')(.+)$|^graines? (?:de |d')(.+)$", seed)
    return (m.group(1) or m.group(2)) if m else None


def plant_from_name(name):
    """Plant name alone ("plant de fraisier" -> "fraisier")"""
    return re.sub(r"^plants? (?:de |d')", '', name)


def plant_product(en, field, plant):
    """Plant products named after it: dye, flour, wine, press cake, seeds"""
    m = re.match(r'^(?:.* )?(\w+) dye$', en)
    if m and m.group(1) in PARTS:
        return 'teinture ' + _de(PARTS[m.group(1)] + ' ' + _de(plant))
    if en.endswith(' dye'):
        return 'teinture ' + _de(plant)
    if en.endswith(' flour'):
        return 'farine ' + _de(plant)
    if en.endswith(' wine'):
        return 'vin ' + _de(plant)
    if en.endswith(' seed press cake'):
        return 'tourteau de graines ' + _de(plant)
    if field == 'seed_singular':
        return 'graine ' + _de(plant)
    if field == 'seed_plural':
        return 'graines ' + _de(plant)
    return None


# ---- Words of the DF language (world names) ----------------------------------------------

FEM_END = ("tion", "sion", "té", "ure", "ance", "ence", "ée", "ie", "ade", "elle", "ette", "ise", "esse",
           "ine", "ière", "eur")
FEM_EUR = {"douleur", "peur", "fureur", "lueur", "chaleur", "couleur", "fleur", "valeur", "vapeur", "rumeur",
           "terreur", "horreur", "splendeur", "grandeur", "ardeur", "lenteur", "pâleur", "saveur", "odeur",
           "noirceur", "candeur", "langueur"}


def guess_gender(noun):
    n = noun.lower()
    if n.endswith("eur"):
        return "f" if n in FEM_EUR else "m"
    return "f" if n.endswith(FEM_END) else "m"


def word_defaults(w):
    """Fills in a word: guessed gender, plural in -s, adjective feminine in -e"""
    if w.get("noun") and w.get("gender") not in ("m", "f"):
        w["gender"] = guess_gender(w["noun"])
    if w.get("noun") and not w.get("plural"):
        w["plural"] = w["noun"] if w["noun"].endswith(("s", "x", "z")) else w["noun"] + "s"
    if w.get("adj_m") and not w.get("adj_f"):
        w["adj_f"] = w["adj_m"] if w["adj_m"].endswith("e") else w["adj_m"] + "e"
    return w


# ---- Powers and curses made up for each world ("interactions" step) ----------------------

def _adj(adj, gender, plural_form):
    a = _fem_word(adj) if gender == "f" else adj
    if gender == "f" and a == adj and not adj.endswith("e"):
        a = adj + "e"
    return _plural_word(a) if plural_form else a


def interaction_name(noun, gender, mod, kind, plural_form):
    """ "sunless ghoul" -> "goule sans soleil": noun, then agreed adjective (A) or complement (C)"""
    n = plural(noun) if plural_form else noun
    return n + " " + (_adj(mod, gender, plural_form) if kind == "A" else mod)


def interaction_raised(name, gender):
    """ "Raised sunless ghoul" (power name in the arena) -> "Goule sans soleil relevée" """
    s = name + " " + _adj("relevé", gender, False)
    return s[:1].upper() + s[1:]


def interaction_raise(name_plural):
    """ "Raise sunless ghoul" (necromancer power in adventure mode) -> "Relever des goules sans soleil" """
    return "Relever des " + name_plural
