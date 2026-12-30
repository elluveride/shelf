"""shelf-agent: the Jarvis assistant daemon (IDEA.md 7).

Layout:
  config.py    paths + ~/.config/shelf/agent.json (on/off, cap, personality); never the API key
  pricing.py   the one price table
  ledger.py    SQLite token/spend ledger in ~/.local/share/shelf/agent/
  keyring.py   API key from the Secret Service (secret-tool / libsecret)
  api.py       streaming Messages API client (stdlib HTTPS + SSE, no SDK)
  system.py    the only module that touches the system (commands, files); swapped for a fake in tests
  tools.py     tool registry with permission tiers (Read / Reversible / Consequential)
  fastpath.py  deterministic local commands that never hit the API
  ollama.py    the server of a local model: address, list, abilities, client
  localturn.py a question or rewrite on a local model: what fits, what small models get wrong
  engine.py    conversations, the tool loop, confirmations, undo
  service.py   D-Bus org.shelf.Agent1 (dbus-next)
"""

MODEL = "claude-opus-5-5"
DBUS_NAME = "org.shelf.Agent1"
DBUS_PATH = "/org/shelf/Agent1"
DBUS_INTERFACE = "org.shelf.Agent1"
