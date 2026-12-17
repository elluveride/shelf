#!/usr/bin/python3
"""Jarvis' tools as a stdio MCP server, for 'Claude account' mode (claude_cli.py).

Claude Code starts this process from the --mcp-config the daemon passes; it holds no tools itself. tools/list and
tools/call go over a private Unix socket to the daemon (SHELF_AGENT_BRIDGE, with the turn's token in
SHELF_AGENT_BRIDGE_TOKEN), which runs every call through Jarvis' own permission tiers: consequential tools show the
confirmation sheet and only run after Allow. Stdlib only, no package imports: it runs as a plain script.

Protocol: MCP over stdio, newline-delimited JSON-RPC 2.0 (initialize, notifications/initialized, ping, tools/list,
tools/call). Calls run on threads so a call waiting on the confirmation sheet doesn't block pings.
"""
import json
import os
import socket
import sys
import threading

PROTOCOL = "2025-06-18"
_write_lock = threading.Lock()


def send(msg: dict):
    data = json.dumps(msg, ensure_ascii=False) + "\n"
    with _write_lock:
        sys.stdout.write(data)
        sys.stdout.flush()


def daemon(req: dict, timeout: float = 3600.0) -> dict:
    path = os.environ.get("SHELF_AGENT_BRIDGE", "")
    req = dict(req, token=os.environ.get("SHELF_AGENT_BRIDGE_TOKEN", ""))
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(timeout)
    try:
        s.connect(path)
        s.sendall((json.dumps(req) + "\n").encode())
        buf = b""
        while not buf.endswith(b"\n"):
            chunk = s.recv(65536)
            if not chunk:
                break
            buf += chunk
    finally:
        s.close()
    return json.loads(buf or b"{}")


def handle(msg: dict):
    mid, method, params = msg.get("id"), msg.get("method", ""), msg.get("params") or {}
    if mid is None:
        return   # notification
    try:
        if method == "initialize":
            result = {"protocolVersion": params.get("protocolVersion") or PROTOCOL,
                      "capabilities": {"tools": {"listChanged": False}},
                      "serverInfo": {"name": "jarvis", "version": "1.0"},
                      "instructions": "Jarvis' tools for this Shelf computer. Consequential tools ask the user first."}
        elif method == "ping":
            result = {}
        elif method == "tools/list":
            r = daemon({"op": "list"}, timeout=30)
            if "error" in r:
                raise RuntimeError(r["error"])
            result = {"tools": r.get("tools", [])}
        elif method == "tools/call":
            r = daemon({"op": "call", "name": params.get("name", ""), "arguments": params.get("arguments") or {}})
            if "error" in r:
                result = {"content": [{"type": "text", "text": r["error"]}], "isError": True}
            else:
                result = {"content": [{"type": "text", "text": str(r.get("content", ""))}],
                          "isError": bool(r.get("isError"))}
        else:
            send({"jsonrpc": "2.0", "id": mid, "error": {"code": -32601, "message": f"unknown method {method}"}})
            return
    except (OSError, ValueError, RuntimeError) as e:
        send({"jsonrpc": "2.0", "id": mid, "error": {"code": -32603, "message": f"Jarvis isn't reachable: {e}"}})
        return
    send({"jsonrpc": "2.0", "id": mid, "result": result})


def main() -> int:
    for line in sys.stdin:
        line = line.strip()
        if not line:
            continue
        try:
            msg = json.loads(line)
        except ValueError:
            continue
        if not isinstance(msg, dict):
            continue
        if msg.get("method") == "tools/call":
            threading.Thread(target=handle, args=(msg,), daemon=True).start()
        else:
            handle(msg)
    return 0


if __name__ == "__main__":
    sys.exit(main())
