#!/usr/bin/env python3
"""Fetch Apple design references into design/references/ (gitignored: Apple-owned text).

  hig/<page>.md      Human Interface Guidelines pages (DocC JSON -> markdown), current revision
  wwdc2025-<id>.md   WWDC25 design session pages incl. transcripts

Used to calibrate design/tokens.json. The owner's Golden Gate reference pack (screenshots/recordings)
remains the final authority for pixels; the HIG gives type ramps, tracking and material guidance.
Stdlib only.
"""
import json
import sys
import urllib.request
from pathlib import Path

OUT = Path(__file__).resolve().parent.parent / "design" / "references"
HIG = "https://developer.apple.com/tutorials/data/design/human-interface-guidelines/{}.json"
PAGES = ["materials", "color", "typography", "dark-mode", "layout", "windows", "toolbars", "sidebars", "menus",
         "the-menu-bar", "app-icons", "sf-symbols", "motion", "accessibility", "buttons", "popovers",
         "search-fields", "dock-menus", "focus-and-selection", "icons", "images", "going-full-screen", "panels",
         "sheets", "alerts", "lists-and-tables", "segmented-controls", "toggles", "sliders", "pop-up-buttons",
         "notifications", "widgets", "designing-for-macos"]
WWDC = {"219": "Meet Liquid Glass", "356": "Get to know the new design system",
        "310": "Build an AppKit app with the new design", "220": "Say hello to the new look of app icons",
        "337": "What's new in SF Symbols 7"}


def get(url: str) -> bytes:
    req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0 (shelf design-refs)"})
    return urllib.request.urlopen(req, timeout=30).read()


def render(node, acc: list) -> None:
    """Minimal DocC render-node -> markdown (paragraphs, headings, tables, lists)."""
    if isinstance(node, list):
        for c in node:
            render(c, acc)
        return
    if not isinstance(node, dict):
        return
    t = node.get("type")
    if t == "text":
        acc.append(node.get("text", ""))
    elif t == "codeVoice":
        acc.append("`" + node.get("code", "") + "`")
    elif t == "reference":
        acc.append("[" + node.get("identifier", "").split("/")[-1] + "]")
    elif t == "heading":
        acc.append("\n" + "#" * (node.get("level", 2) + 1) + " " + node.get("text", "") + "\n")
    elif t == "paragraph":
        render(node.get("inlineContent", []), acc)
        acc.append("\n\n")
        return
    elif t == "table":
        for row in node.get("rows", []):
            cells = []
            for cell in row:
                a: list = []
                render(cell, a)
                cells.append(" ".join("".join(a).split()))
            acc.append("| " + " | ".join(cells) + " |\n")
        acc.append("\n")
        return
    elif t == "listItem":
        acc.append("- ")
    for k in ("inlineContent", "content", "items"):
        if k in node:
            render(node[k], acc)


def main() -> int:
    (OUT / "hig").mkdir(parents=True, exist_ok=True)
    failed = []
    for page in PAGES:
        try:
            j = json.loads(get(HIG.format(page)))
        except Exception as e:  # noqa: BLE001 - report and continue
            failed.append(f"hig/{page}: {e}")
            continue
        acc: list = []
        render(j.get("primaryContentSections", []), acc)
        title = j.get("metadata", {}).get("title", page)
        abstract = "".join(x.get("text", "") for x in j.get("abstract", []))
        (OUT / "hig" / f"{page}.md").write_text(
            f"# {title}\nSource: https://developer.apple.com/design/human-interface-guidelines/{page}\n\n"
            f"{abstract}\n\n{''.join(acc)}", encoding="utf-8")
        print(f"hig/{page}.md")
    # WWDC pages are HTML; keep the transcript text only.
    import html
    import re
    for sid, title in WWDC.items():
        url = f"https://developer.apple.com/videos/play/wwdc2025/{sid}/"
        try:
            page = get(url).decode("utf-8", "replace")
        except Exception as e:  # noqa: BLE001
            failed.append(f"wwdc {sid}: {e}")
            continue
        m = re.search(r'id="transcript-content".*?</section>', page, re.S)
        body = html.unescape(re.sub(r"<[^>]+>", " ", m.group(0) if m else page))
        body = re.sub(r"[ \t]+", " ", body)
        (OUT / f"wwdc2025-{sid}.md").write_text(f"# WWDC25 {sid}: {title}\nSource: {url}\n\n{body}", encoding="utf-8")
        print(f"wwdc2025-{sid}.md")
    for f in failed:
        print("FAILED", f, file=sys.stderr)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
