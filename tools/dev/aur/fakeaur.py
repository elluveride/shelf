#!/usr/bin/env python3
"""A made-up AUR on 127.0.0.1: the RPC, the git repositories (read as plain files), a key server and source files. No real package in it.
  fakeaur.py serve <dir>                    port in <dir>/port, requests in <dir>/requests
  fakeaur.py publish <dir> <base> <json>    a new commit of a package base:
      {"pkgver", "pkgrel", "depends", "makedepends", "keys", "sources", "arch", "packages": {name: {"depends", "provides", "conflicts"}},
       "files": {path: text}, "rpc": {"Maintainer": null, "NumVotes": 3, ...}}
<dir>/down makes every answer a 503; files in <dir>/src are at /src/."""
import json
import os
import pathlib
import subprocess
import sys
import time
import urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

D = pathlib.Path(sys.argv[2])


def srcinfo(base, s):
    out = [f"pkgbase = {base}", f"\tpkgdesc = {s.get('pkgdesc', base + ', made up')}", f"\tpkgver = {s.get('pkgver', '1.0')}", f"\tpkgrel = {s.get('pkgrel', '1')}"]
    out += [f"\tarch = {a}" for a in s.get("arch", ["any"])]
    for key, name in (("depends", "depends"), ("makedepends", "makedepends"), ("sources", "source"), ("keys", "validpgpkeys")):
        out += [f"\t{name} = {v}" for v in s.get(key, [])]
    for name, p in s.get("packages", {base: {}}).items():
        out += ["", f"pkgname = {name}"]
        for key in ("depends", "provides", "conflicts"):
            if key in p:
                out += [f"\t{key} = {v}" for v in p[key]] or [f"\t{key} = "]
    return "\n".join(out) + "\n"


def publish(base, s):
    work, bare = D / "work" / base, D / "git" / (base + ".git")
    env = dict(os.environ, GIT_CONFIG_GLOBAL="/dev/null", GIT_CONFIG_NOSYSTEM="1", GIT_AUTHOR_NAME="a", GIT_AUTHOR_EMAIL="a@invalid",
               GIT_COMMITTER_NAME="a", GIT_COMMITTER_EMAIL="a@invalid")

    def git(*a):
        subprocess.run(["git", "-C", str(work), *a], check=True, env=env, stdout=subprocess.DEVNULL)
    if not work.exists():
        work.mkdir(parents=True)
        subprocess.run(["git", "init", "-q", "-b", "master", str(work)], check=True, env=env)
        subprocess.run(["git", "init", "-q", "--bare", "-b", "master", str(bare)], check=True, env=env)
    git("rm", "-rfq", "--ignore-unmatch", ".")
    files = {"PKGBUILD": f"# {base}\npkgname={base}\npkgver={s.get('pkgver', '1.0')}\npackage() {{\n  true\n}}\n", ".SRCINFO": srcinfo(base, s), **s.get("files", {})}
    for path, text in files.items():
        f = work / path
        f.parent.mkdir(parents=True, exist_ok=True)
        if text.startswith("link:"):
            f.symlink_to(text[5:])
        else:
            f.write_text(text)
    git("add", "-Af")
    git("commit", "-qm", "x", "--allow-empty")
    git("push", "-q", "--force", str(bare), "master")
    subprocess.run(["git", "-C", str(bare), "update-server-info"], check=True, env=env)
    now = int(time.time())
    entries = []
    for name, p in s.get("packages", {base: {}}).items():
        entries.append({"Name": name, "PackageBase": base, "Version": f"{s.get('pkgver', '1.0')}-{s.get('pkgrel', '1')}",
                        "Description": s.get("pkgdesc", name + ", made up"), "Maintainer": "somebody", "NumVotes": 120, "Popularity": 1.5, "OutOfDate": None,
                        "FirstSubmitted": now - 900 * 86400, "LastModified": now - 9 * 86400, "URL": "https://example.org/" + name,
                        "License": ["GPL-3.0-or-later"], "Provides": p.get("provides", []), "Depends": s.get("depends", []), **s.get("rpc", {})})
    (D / "rpc").mkdir(exist_ok=True)
    (D / "rpc" / (base + ".json")).write_text(json.dumps(entries))


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def send(self, code, body, kind="application/json"):
        self.send_response(code)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        with open(D / "requests", "a") as f:
            f.write(self.path + "\n")
        if (D / "down").exists():
            return self.send(503, b"down")
        u = urllib.parse.urlsplit(self.path)
        q = urllib.parse.parse_qs(u.query)
        path = urllib.parse.unquote(u.path)
        everything = [p for f in sorted((D / "rpc").glob("*.json")) for p in json.loads(f.read_text())] if (D / "rpc").exists() else []
        if path.startswith("/rpc/v5/"):
            what, _, text = path[8:].partition("/")
            if what == "search":
                if len(text) < 2:
                    return self.send(200, json.dumps({"error": "Query arg too small.", "resultcount": 0, "results": [], "type": "error", "version": 5}).encode())
                if q.get("by") == ["provides"]:
                    hits = [p for p in everything if p["Name"] == text or any(x.split("=")[0] == text for x in p["Provides"])]
                else:
                    hits = [p for p in everything if text.lower() in p["Name"].lower() or text.lower() in (p["Description"] or "").lower()]
            else:
                hits = [p for p in everything if p["Name"] in q.get("arg[]", [])]
            return self.send(200, json.dumps({"resultcount": len(hits), "results": hits, "type": what, "version": 5}).encode())
        if path == "/pks/lookup":
            f = D / "keys" / q.get("search", [""])[0]
        else:
            f = (D if path.startswith("/src/") else D / "git") / path.lstrip("/")
        if ".." in path or not f.is_file():
            return self.send(404, b"no")
        self.send(200, f.read_bytes(), "application/octet-stream")


if sys.argv[1] == "publish":
    publish(sys.argv[3], json.loads(sys.argv[4]))
else:
    D.mkdir(parents=True, exist_ok=True)
    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    (D / "port.new").write_text(str(server.server_address[1]))
    (D / "port.new").rename(D / "port")
    server.serve_forever()
