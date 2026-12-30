# Jarvis: where its parts are

For somebody who works on the assistant. What it does and why is in [agent/README.md](../agent/README.md); this is the map.

## The parts

| Part | Where |
|---|---|
| The daemon `shelf-agent`: conversations, tools, permissions, memory, calendar, voice. Python, asyncio | `agent/shelf_agent/` |
| Its D-Bus interface; the head of the file lists the methods and signals | `agent/shelf_agent/service.py` |
| The app: all conversations | `apps/jarvis/` |
| The shell's side: a client of the daemon | `shell/backend/jarvis.{h,cpp}` |
| Answer card in Spotlight, voice pill, Write with Jarvis | `shell/spotlight/AnswerCard.qml`, `shell/voice/VoicePill.qml`, `shell/jarvis/WritePanel.qml` |
| The cards (weather, windows, reminders, events, notes) | `apps/jarvis/qml/JarvisCard.qml` |
| Settings > Jarvis | `apps/settings/qml/panes/Jarvis*.qml`, `apps/settings/src/jarvissettings.{h,cpp}` |
| Helpers for nested tests | `tools/dev/jarvis-*` |

## How they talk

```
Spotlight, voice pill, Write with Jarvis ─┐
Jarvis app ───────────────────────────────┼─ D-Bus org.shelf.Agent1 ─ shelf-agent ─┬─ Anthropic's API (a key)
Finder > Ask Jarvis (through the app) ────┘                                        ├─ the `claude` program (a Claude plan)
Settings > Jarvis ─ agent.json and D-Bus ──────────────────────────────────────────└─ Ollama on this computer
```

- `Ask` returns at once with the conversation's id. The answer comes as signals: `Delta` (text), `Card`, `Notice` (what was done, with Undo),
  then `Done` or `Error`.
- Before anything with consequences the daemon sends `ToolRequest` and waits. Only `Confirm(id, true)`, sent by a click on Allow, lets it
  run. The shell and the app show the sheet; neither decides anything.
- Settings are `~/.config/shelf/agent.json`, the daemon's data is `~/.local/share/shelf/agent/`. A key is in the keyring only.
- When the daemon isn't there, the card says so.
- A new tool goes into `agent/shelf_agent/tools.py`, in one of the three tiers (Read, Reversible, Consequential), with a task in
  `agent/tests/test_tasks.py`. A method or signal that changes in `service.py` has to change in its clients too: `shell/backend/jarvis.cpp`,
  `apps/jarvis/src/agent.cpp`, `apps/settings/src/jarvissettings.cpp`.

## Tests, without an account or a key

Nothing here reaches Anthropic or costs anything: `agent/tests/mock_api.py` stands in for the API, `fake_claude.py` for the `claude` program
and `fake_ollama.py` for Ollama.

```sh
python3 -m unittest discover -s agent/tests -p 'test_[!d]*.py'   # the engine; needs no build
ctest --test-dir build -R 'agent|jarvis'                         # also the daemon on a private D-Bus and the app (needs python-dbus-next)
```

To see it in the shell, with the real daemon and the stand-in answering (from the top folder; the picture lands in OUT, which is emptied first):

```sh
SHELL_WRAP="bash tools/dev/jarvis-wrap.sh" tools/dev/kwin-shot.sh build OUT "dark-jarvis:What's a good warm-up before a 5K?"
JARVIS_BACKEND=claude SHELL_WRAP="bash tools/dev/jarvis-wrap.sh" tools/dev/kwin-shot.sh build OUT "dark-jarvis:Clean up the old screenshots on my Desktop"
```

The daemon runs with `--dry-run` there, so even an allowed command isn't carried out.
