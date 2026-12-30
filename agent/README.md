# shelf-agent (Jarvis)

Shelf's assistant daemon (IDEA.md 7): Python 3 + asyncio, D-Bus `org.shelf.Agent1` on the session bus, Claude Opus 5.5
(`claude-opus-5-5`) through the streaming Messages API (stdlib HTTPS + SSE, no SDK). The shell's Spotlight Ask row /
Tab and the menu bar Jarvis button talk to it (`shell/backend/jarvis.*`, `shell/spotlight/AnswerCard.qml`);
System Settings > Jarvis configures it (`apps/settings/src/jarvissettings.*`).

## Signing in with Claude (default without an API key)
Jarvis can run on the owner's Claude Pro/Max plan instead of a paid API key, through the official Claude Code CLI
(Anthropic: "Use the Claude Agent SDK with your Claude plan", support.claude.com/en/articles/15036540: `claude -p`
and Agent SDK use draw from the plan's limits). The daemon never reads or stores Claude credentials; `claude` owns the
login. Setup: System Settings > Jarvis shows two steps, Install… (Terminal runs Anthropic's installer, `curl -fsSL
https://claude.ai/install.sh | bash`, after a sheet that shows the command; the AUR package `claude-code` works too) and
Sign In… (Terminal runs `claude auth login`; the browser sign-in is yours). Each step reports how it ended: cancelled,
closed, failed, too old (Update… runs `claude update`). Status comes from `claude --version` (at least 2.1.257, the version that
brought `--system-prompt-snapshot`) and `claude auth status` (JSON, exit 0 = signed in).

`authMode` in agent.json: `auto` (default: the API key if one is saved, else the Claude account), `claude`, `apiKey`;
`claudePath` pins the binary (otherwise PATH, then `~/.local/bin/claude`), `claudeModel` overrides the model.
How a turn runs (`shelf_agent/claude_cli.py`, flags from code.claude.com/docs/en/cli-reference and /headless):

    claude -p --input-format stream-json --output-format stream-json --verbose --include-partial-messages
           --model claude-opus-5-5 --system-prompt <personality + rules + memories> --system-prompt-snapshot off
           --tools "" | WebSearch   --disallowedTools Bash Edit Write NotebookEdit WebFetch
           --mcp-config <jarvis bridge> --strict-mcp-config --allowedTools mcp__jarvis[,WebSearch]
           --permission-mode default --disable-slash-commands --max-turns 16 [--resume <session_id>]

One process per Ask (Cancel kills its process group). Claude Code has no built-in tool that touches the machine;
Jarvis' own tools reach it through `shelf_agent/mcp_bridge.py`, a stdio MCP server Claude Code spawns, which forwards
`tools/call` over a private Unix socket to the daemon, so every call goes through the same tiers and confirmation
sheet as API mode. The Claude Code session id (system/init) is stored per conversation and resumed with `--resume`;
if the session is gone, the turn starts fresh with a recap. Usage is recorded with tokens at $0 (`billing = 'plan'`)
and shown as "Included with your Claude plan"; the spend cap doesn't apply. `ANTHROPIC_API_KEY` is stripped from
the CLI's environment so it can't override the plan login. Tests: `tests/fake_claude.py` (a fake CLI speaking the same
stream-json + MCP protocol), `tests/test_claude.py`, the task suite in both modes (`test_tasks.ClaudeTaskSuite`),
`e2e_dbus.py --claude`; harness: `JARVIS_BACKEND=claude` in `tools/dev/jarvis-wrap.sh`.

## On this computer (Ollama)
`"authMode": "local"` with `localModel` (`"qwen3:4b"`) in agent.json, chosen in System Settings > Jarvis > Run Jarvis. `shelf_agent/ollama.py` is the only
way to the server (`http://127.0.0.1:11434`, or `localUrl` for another port); its head lists what Ollama's Messages API lacks and the source it was read from.
`shelf_agent/localturn.py` runs a question or a rewrite. Tiers, sheets, cards, memory and history are the engine's own.

**Private means private.** Nothing goes to Anthropic, whatever fails: no path leads from this mode to another one.
- Loopback addresses only, as numbers; no proxies, no redirects, the peer checked after connecting.
- Ollama's own cloud is shut out as well: a local server passes `name:cloud` models and models with a `remote_host` on to ollama.com. They aren't listed,
  `/api/show` is read before every question, and the name goes out as `name:tag:local`, with which Ollama itself refuses such a model.
- No web search: Ollama would run Anthropic's search tool on ollama.com.
- The Claude CLI isn't started and the keyring isn't asked, not even for the status.
- A conversation a local model took part in never goes to Claude later (`history.sqlite3`, column `local`); continuing it with Claude is refused with words.
  Memories are shared by all modes, and MCP servers get what their tools are called with.
- A damaged agent.json, or an unknown `authMode`, asks nobody: it may have said "local".

**What fits.** Ollama gives a model 4,096 tokens of context unless the model or `OLLAMA_CONTEXT_LENGTH` says otherwise, and a request can't change that. Jarvis' tools
alone take about 3,700. So the tools go along in the order of `localturn.PRIORITY` until a quarter is left for the question; then the newest part of the
conversation. `GiveLocalRoom` ("Make Room" in Settings) lets Ollama make a copy `jarvis-<name>` with 16,384: the same files, no download, more memory while it runs;
`ollama rm jarvis-<name>` takes it back. Models without the "tools" ability only talk, ones without "vision" get no pictures; Settings says both. Thinking is
switched off where a model can do without, because on a processor it means minutes; one that can't (qwen3:4b) would think aloud in its answer when told to
stop, so there it stays on, apart from the answer, and the card says that it is thinking.

**What small models get wrong** ends in words: a tool that wasn't offered or input that doesn't fit its schema never reaches a sheet; the same call after Don't
Allow is refused without asking again; three wrong calls, three equal calls, three refusals, 12 rounds or an answer going in circles end the turn; so do 5 minutes
without a first word, 90 seconds of silence in the middle, and 15 minutes of work on one question. A call written as text doesn't run. A rewrite that stops early
is an error, never a result, because Replace would put it into somebody's text.

Tests: `tests/fake_ollama.py` stands in for the server; `tests/test_local.py` (class `Private` proves the first part with servers that record every connection and
Python's audit hook, which sees every connection, name lookup and program), `test_tasks.LocalTaskSuite`, `tests/e2e_local.py` with the real daemon.

A real model: `python3 agent/tests/local_tasks.py --model qwen3:4b` runs the 20 tasks of M5 and writes the list of what it managed, in a throwaway folder with
commands, apps and settings only written down (`--stand-in` tries the run without a model).

Nested check of Settings, Spotlight and the sheet with the stand-in: `tools/dev/jarvis-local.sh <build> <out> light|dark`; `JARVIS_BACKEND=ollama` in
`tools/dev/jarvis-wrap.sh` for other drivers. Tried once with a real model (qwen3:4b, three processor cores, 4,096 tokens): 10 of the 20 tasks, minutes for each.
When it missed one it had mostly thought until the window was full, or the tool had been left out for lack of room.

## When Claude can't answer
Every failure ends the turn with one or two sentences: what happened and what to do next. Messages that name "Settings >
Jarvis" get a link to it in the card. Nothing waits forever (`claude_cli.py`: `START_TIMEOUT` 45 s for the first line, `STALL_TIMEOUT`
150 s of silence while no tool or confirmation sheet is open; API mode: 15 s to connect, 120 s of silence).

| What | How it's noticed | What it says |
|---|---|---|
| Not installed / too old / won't start | no binary; unknown option or version; exit 126, 127 | Settings > Jarvis, with the matching button |
| Not signed in, login expired | `authentication_failed`, "/login" | Sign In… |
| Plan limit | `rate_limit` + `rate_limit_event` | when it resets, and what still works |
| Offline | 3 `system/api_retry` events without an HTTP status, or a connection error | check the internet connection |
| Servers busy | `overloaded`, 5xx | the CLI's retries run ("Claude is busy, trying again"), then: try again in a minute |
| Hanging | the timeouts above; the process group is killed | try again |
| Killed | exit by signal | try again |

`FAKE_CLAUDE_FAIL` in `tests/fake_claude.py` plays each of them; `tests/test_failures.py`.

## Screen awareness (off by default)
`"screenAwareness": true` in agent.json (System Settings > Jarvis > Screen). Only then, and only when a question is asked from
Spotlight, the menu bar or by voice, the shell takes one picture of the front window (KWin ScreenShot2.CaptureWindow, at most
1568 px) and calls `AskWithScreen` / `StopListeningWithScreen`. `shelf_agent/screen.py` reads the window's text through AT-SPI and
decides what goes along; the table at its top is the policy. In short: nothing when the screen is locked, for password managers, or
when the window can't be checked; text without a picture when a password field is showing. The card says what was
shared before anything is sent. Questions from the Jarvis app and Write with Jarvis never include a window.

- Picture and text stay in memory. `history.sqlite3` gets a note instead, and they are dropped when the turn ends, so a follow-up
  brings the window as it is then. Jarvis' answer is kept like any other and may describe what it saw.
- What a window shows is outside content: actions proposed after it always need the sheet.
- Claude account mode: the picture goes to `claude -p` on stdin as a base64 block, and that turn runs with
  `--no-session-persistence` so the CLI keeps no transcript. Such a turn can't be resumed; the next one starts a new session with the
  conversation so far as text. Whether the real CLI writes anything else (debug logs) was not checked.
- Accessibility: apps only describe their windows while `org.a11y.Status.IsEnabled` is on. The daemon turns it on at login and Settings
  when the switch is flipped, only with this feature. Apps that were already running may need a restart; until then nothing is shared.
- A password field an app doesn't expose as one (a custom drawn field, a picture of one, a terminal) can't be recognized.

## Giving it a key
System Settings > Jarvis > Use an API key instead > paste > Save. The key goes to the Secret Service (KWallet) via
`secret-tool` and nowhere else; the daemon looks it up per request. Same thing by hand:

    secret-tool store --label "Jarvis (Anthropic API key)" application shelf-agent type anthropic-api-key

`~/.config/shelf/agent.json` holds `enabled`, `monthlyCapUsd`, `personality`, `webSearch`, `memory`, `historyDays`,
`mcpServers`, `screenAwareness` and `voice`; a key written there is ignored. Usage/spend: `~/.local/share/shelf/agent/usage.sqlite3`;
prices in `shelf_agent/pricing.py` (one table).

## Memory and history
`remember` / `forget_memory` (Reversible, Undo chip) write `~/.local/share/shelf/agent/memory.sqlite3`; every request
re-reads it into the system prompt (after the cache breakpoint). After outside content entered a conversation both
tools escalate to a confirmation sheet, so a file or MCP result can't plant memories. System Settings > Jarvis >
Memory lists and deletes rows in the same file; `"memory": false` removes the tools and the prompt block.
Conversations (API messages + what the user saw: messages, sheets with their answer, chips, errors) live in
`history.sqlite3` for the Jarvis app; `historyDays` prunes unpinned ones at daemon start.

## Reminders, calendar and notes
Local only, no accounts. Reminders (`reminders.py`) and events (`events.py`) are SQLite files beside `memory.sqlite3`; the shell's Calendar widget
shows the next events from `calendar/upcoming.json`, which the daemon replaces on every change (the shell never calls or starts it for that).
An event can have an alert (`ALERTS` in `events.py`), told the way reminders are (`reminders.Watch`). The notification's hint
`x-shelf-jarvis` (`event:<key>` or `app`) says what a click opens; the shell opens it alone, so it works whatever became of the daemon.
Calendar files: the Jarvis app opens them, `PreviewCalendar` reads them (`ics.py`; sizes, damage and unknown rules in its limits), and only `AddCalendar` with the
token of exactly what was shown adds something. `UndoCalendar` takes the last one back row by row, except rows that differ from what the import left. Repeating events are rules (`repeats.py`), never copies; `add_event` takes the simple ones (`parse_repeat` in
`events.py`), and whatever it can't add is refused with words for the model instead of being rounded. Notes (`notes.py`) are text files in `~/Documents/Notes` (or the Documents folder of `user-dirs.dirs`), and the note
on the desktop's Notes widget is not one of them. A new note never replaces a file, Undo gives up once somebody changed the note, and
deleting moves it to the Trash. Listing and reading run freely, adding shows Undo, deleting asks. What events and notes say is outside
content, so after listing or reading them every change asks.

## MCP servers
`"mcpServers": {"name": {"command": "...", "args": [...], "env": {...}} | {"url": "http(s)://.../mcp", "headers": {...}},
"readOnly": false, "enabled": true}` (stdio JSON-RPC or streamable HTTP; `shelf_agent/mcp.py`, stdlib only). Tools
appear to the model as `mcp__<server>__<tool>`. Every MCP tool is Consequential (sheet shows server, tool and exact
JSON arguments) unless the user marked the server read-only in Settings; server-side `readOnlyHint`s are ignored.
Results are outside content. Mock server for tests/harness: `agent/tests/mock_mcp.py --stdio | --http [--sse]`.

## Voice (push-to-talk)
Opt+Space held = talk, release = send; a tap toggles listening. The shell's pill (shell/voice/VoicePill.qml) calls
`StartListening`/`StopListening`; the daemon records (`voice.recordCommand`, else pw-record/parecord/arecord), runs
STT (`voice.sttCommand` with `{wav}`, else `whisper-cli` + a ggml model in `~/.local/share/shelf/agent/whisper/`)
and asks; answers to spoken questions are spoken sentence by sentence (`voice.ttsCommand`, else `piper` + an .onnx
voice in `~/.local/share/shelf/agent/piper/`, into pw-play/aplay). Missing pieces show as "Voice needs whisper.cpp:
…" in the pill and in Settings. Fake chain used by the tests: `{"voice": {"recordCommand": "bash -c 'echo RIFF >
\"$0\"; exec sleep 60' {wav}", "sttCommand": "bash -c 'echo set a timer for 5 minutes' {wav}"}}`.

## Write with Jarvis / Ask Jarvis
Opt+Cmd+J or Edit > Write with Jarvis… (every app's Edit menu in the menu bar) opens the shell's panel on the selection
(primary selection, else the clipboard): `Rewrite(mode, text)` is a tool-less request whose selection is data; Copy
puts the result on the clipboard. From the right-click menu of a field in a Shelf app there is also Replace: the panel hands the result to that app
(`org.shelf.Field`, `shelfkit/typing/textbridge.h`), which puts it in the selection's place only while the field's text is unchanged. Finder's context menu > Ask Jarvis hands the files to the Jarvis app
(`org.shelf.Jarvis.AttachFiles`, or `shelf-jarvis --ask-files`), which sends them with `AskWithFiles`: their contents
go along as data and the conversation is marked as holding outside content.

## Permission tiers (IDEA.md 7.4)
`shelf_agent/tools.py`: Read tools run freely, Reversible ones run and send a `Notice` with an undo id, Consequential
ones (shell, write, move, delete) always send `ToolRequest` with the exact command and wait for `Confirm`.
`system.ApprovalGuard` refuses any consequential execution whose request id wasn't approved by `Confirm(id, true)`.
Outside content (files, clipboard, command output, web results) marks the conversation; later requests say so.

## Tests (mock API only; never the real one)

    python3 -m unittest discover -s agent/tests            # engine, fast path, cap, key, SSE, memory, history, MCP,
                                                           # voice, rewrite + 42 scripted tasks (M5 gate: 20)
    ctest --test-dir build -R "agent|jarvis"               # + agent-dbus-e2e and the Jarvis app's UI flow (dbus-next)
    python3 agent/tests/mock_api.py --port 8765            # standalone mock with keyword demo replies

Nested-KWin screenshots with the real daemon against the mock:

    SHELL_WRAP="bash tools/dev/jarvis-wrap.sh" tools/dev/kwin-shot.sh build OUT \
        "dark-jarvis:What's a good warm-up before a 5K?" "dark-jarvis:Clean up the old screenshots on my Desktop"

Dev venv for dbus-next without sudo: `uv venv .venv --python /usr/bin/python3 && uv pip install --python .venv/bin/python dbus-next`.

Harness helpers: `JARVIS_AGENT_JSON='{...}'` seeds the scenario's agent.json (fake voice, MCP servers);
`tools/dev/jarvis-app-shot.sh` (SHOT_APP_CMD) seeds conversations and opens the app; `tools/dev/jarvis-settings-pre.sh`
(SHOT_PRE_CMD) seeds memories; `--open voice` holds Opt+Space; `--open write:<text>` opens Write with Jarvis.

## Not built yet
Wake word (docs/wake-word.md: what it would take), polkit for root actions, Ask Jarvis on selected text/images in other apps'
context menus (only Finder files so far), Replace for Write with Jarvis in other people's apps (it copies the result there).
