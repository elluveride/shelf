#!/usr/bin/env python3
"""first-theme.py PROFILE [THEME.css]: put Shelf's lyrics theme into Better Lyrics, before the profile's very first start.

Better Lyrics has no file or setting for this; it keeps the theme in Firefox's extension storage, which is
PROFILE/storage-sync-v2.sqlite. That file does not exist until the browser has run once. So: if it exists, this does
nothing at all, and a theme of the owner's can never be overwritten. If anything goes wrong the app simply starts with
Better Lyrics' own look.
"""
import json, os, sqlite3, sys

EXT = "betterlyrics@boidu.dev"
SCHEMA = """
PRAGMA page_size = 32768;
PRAGMA auto_vacuum = 2;
CREATE TABLE storage_sync_data (ext_id TEXT NOT NULL PRIMARY KEY, data TEXT, sync_change_counter INTEGER NOT NULL DEFAULT 1);
CREATE TABLE storage_sync_mirror (guid TEXT NOT NULL PRIMARY KEY, ext_id TEXT UNIQUE, data TEXT
    CHECK((ext_id IS NULL AND data IS NULL) OR (ext_id IS NOT NULL AND data IS NOT NULL)));
CREATE TABLE meta (key TEXT PRIMARY KEY, value NOT NULL) WITHOUT ROWID;
PRAGMA user_version = 2;
"""


def main(profile, theme):
    db = os.path.join(profile, "storage-sync-v2.sqlite")
    if os.path.exists(db) or os.path.exists(os.path.join(profile, "prefs.js")):
        return "not the first start, nothing changed"
    with open(theme, encoding="utf-8") as f:
        data = {"customCSS": f.read(), "cssStorageType": "sync", "cssCompressed": False}
    os.makedirs(profile, exist_ok=True)
    tmp = f"{db}.{os.getpid()}.new"
    try:
        con = sqlite3.connect(tmp)
        con.executescript(SCHEMA)
        con.execute("INSERT INTO storage_sync_data (ext_id, data) VALUES (?, ?)", (EXT, json.dumps(data)))
        con.commit()
        con.close()
        os.link(tmp, db)  # unlike a rename, this refuses to replace a file that appeared meanwhile
    finally:
        if os.path.exists(tmp):
            os.unlink(tmp)
    return "theme put in place"


if __name__ == "__main__":
    here = os.path.dirname(os.path.abspath(__file__))
    print(main(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else os.path.join(here, "lyrics-theme.css")))
