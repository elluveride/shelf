# shelf-agent (Jarvis)

Shelf's assistant daemon (IDEA.md 7): Python 3 + asyncio, D-Bus `org.shelf.Agent1` on the session bus, Claude Opus 5.5
(`claude-opus-5-5`) through the streaming Messages API (stdlib HTTPS + SSE, no SDK). The shell's Spotlight Ask row /
Tab and the menu bar Jarvis button talk to it (`shell/backend/jarvis.*`, `shell/spotlight/AnswerCard.qml`);
System Settings > Jarvis configures it (`apps/settings/src/jarvissettings.*`).

## Giving it a key
System Settings > Jarvis > Anthropic API Key > paste > Save. The key goes to the Secret Service (KWallet) via
`secret-tool` and nowhere else; the daemon looks it up per request. Same thing by hand:

    secret-tool store --label "Jarvis (Anthropic API key)" application shelf-agent type anthropic-api-key

`~/.config/shelf/agent.json` holds only `enabled`, `monthlyCapUsd`, `personality`, `webSearch`; a key written there is
ignored. Usage/spend: `~/.local/share/shelf/agent/usage.sqlite3`; prices in `shelf_agent/pricing.py` (one table).

## Permission tiers (IDEA.md 7.4)
`shelf_agent/tools.py`: Read tools run freely, Reversible ones run and send a `Notice` with an undo id, Consequential
ones (shell, write, move, delete) always send `ToolRequest` with the exact command and wait for `Confirm`.
`system.ApprovalGuard` refuses any consequential execution whose request id wasn't approved by `Confirm(id, true)`.
Outside content (files, clipboard, command output, web results) marks the conversation; later requests say so.

## Tests (mock API only; never the real one)

    python3 -m unittest discover -s agent/tests            # engine, fast path, cap, key, SSE, 25 scripted tasks
    ctest --test-dir build -R agent                        # + agent-dbus-e2e (needs python-dbus-next or .venv)
    python3 agent/tests/mock_api.py --port 8765            # standalone mock with keyword demo replies

Nested-KWin screenshots with the real daemon against the mock:

    SHELL_WRAP="bash tools/dev/jarvis-wrap.sh" tools/dev/kwin-shot.sh build OUT \
        "dark-jarvis:What's a good warm-up before a 5K?" "dark-jarvis:Clean up the old screenshots on my Desktop"

Dev venv for dbus-next without sudo: `uv venv .venv --python /usr/bin/python3 && uv pip install --python .venv/bin/python dbus-next`.

## Not built yet (TODO hooks in engine.py / Spotlight.qml)
Voice (whisper.cpp STT, Piper TTS, Opt+Space, wake word), MCP client, screen awareness, memory store, the Jarvis
chat app (history/search/pins), polkit for root actions, Write with Jarvis / context-menu Ask.
