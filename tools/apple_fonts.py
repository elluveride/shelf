"""Downloads Apple's own fonts from Apple, for `shelf-assets fetch-fonts`. Not in the free source tree (tools/dev/vm/clean-sources.py) and
not in packages for others: without this file shelf-assets has no such command, install.sh downloads no fonts, and Shelf writes in Inter
and JetBrains Mono, which come from Arch's packages."""
from pathlib import Path

DMGS = ("SF-Pro", "SF-Compact", "SF-Mono", "NY")
URL = "https://devimages-cdn.apple.com/design/resources/download/{}.dmg"  # developer.apple.com/fonts


def fetch(dest: Path) -> None:
    """From Apple's own CDN, not from third-party mirrors"""
    import urllib.request
    dest.mkdir(parents=True, exist_ok=True)
    for name in DMGS:
        out = dest / f"{name}.dmg"
        if out.exists() and out.stat().st_size > 0:
            print(f"have      {out}")
            continue
        print(f"download  {URL.format(name)}")
        tmp = out.with_suffix(".part")
        urllib.request.urlretrieve(URL.format(name), tmp)
        tmp.replace(out)
