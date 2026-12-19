"""Downloads the dfint dictionaries for a language (build/sources/<lang>/)

dfint (https://github.com/dfint) maintains community translations of DF, done on
Transifex. We take two files from it, without redistributing them:
  dfint_dictionary.csv  executable texts (menus, announcements, fragments)
  dfint_objects.csv     raw names (creatures, plants, materials, items...)

Usage: py tools/fetch_dfint.py <lang>
The language name on dfint's side is the "dfint" key of langs/<lang>/config.json
"""
import sys
import urllib.parse
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from tradlib import Lang  # noqa: E402

BASE = "https://raw.githubusercontent.com/dfint/autobuild/main/translation_build"
FILES = {"dfint_dictionary.csv": "csv/{lang}/dfint_dictionary.csv",
         "dfint_objects.csv": "csv_objects/{lang}/dfint_dictionary.csv"}


def main(argv):
    if not argv:
        print(__doc__)
        return
    L = Lang(argv[0])
    name = L.config.get("dfint")
    if not name:
        raise SystemExit(f"pas de clé « dfint » dans langs/{L.code}/config.json")
    for dst, path in FILES.items():
        url = f"{BASE}/{path.format(lang=urllib.parse.quote(name))}"
        with urllib.request.urlopen(url, timeout=60) as r:
            data = r.read()
        (L.sources / dst).write_bytes(data)
        print(f"{dst} : {len(data) // 1024} Kio <- {url}")


if __name__ == "__main__":
    main(sys.argv[1:])
