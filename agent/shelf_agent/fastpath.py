"""Local fast path (IDEA.md 7.1): timers, volume, brightness, Dark Mode, Wi-Fi/Bluetooth and "open <app>" are parsed
with fixed rules and run on this machine. They never reach the API, need no key and cost nothing.

parse() maps an utterance to a reversible tool call (tool name, input) from tools.py, so the fast path and Opus share
one implementation, one tier and one Undo. Anything the rules don't recognise returns None and goes to Opus.
"""
import re

_NUM_WORDS = {"a": 1, "an": 1, "one": 1, "two": 2, "three": 3, "four": 4, "five": 5, "six": 6, "seven": 7,
              "eight": 8, "nine": 9, "ten": 10, "eleven": 11, "twelve": 12, "fifteen": 15, "twenty": 20,
              "thirty": 30, "forty": 40, "forty-five": 45, "fortyfive": 45, "sixty": 60, "ninety": 90}
_UNITS = {"s": 1, "sec": 1, "secs": 1, "second": 1, "seconds": 1, "m": 60, "min": 60, "mins": 60, "minute": 60,
          "minutes": 60, "h": 3600, "hr": 3600, "hrs": 3600, "hour": 3600, "hours": 3600}
_NUM = r"(\d+(?:\.\d+)?|" + "|".join(sorted(map(re.escape, _NUM_WORDS), key=len, reverse=True)) + r")"
_UNIT = r"(" + "|".join(sorted(_UNITS, key=len, reverse=True)) + r")"
_DUR = rf"{_NUM}[ -]?{_UNIT}(?:\s+(?:and\s+)?{_NUM}[ -]?{_UNIT})?"
_ON = r"(?:on|enable|activate|start)"
_OFF = r"(?:off|disable|deactivate|stop)"
_WIFI = r"(wi-?fi|wireless|wlan)"
_BT = r"(bluetooth)"


def normalise(text: str) -> str:
    t = text.strip().lower()
    t = re.sub(r"^(?:hey\s+|ok\s+|okay\s+)?jarvis[,:!]?\s*", "", t)
    t = re.sub(r"^(?:please|can you|could you|would you)\s+", "", t)
    t = re.sub(r"[.!?]+$", "", t)
    t = re.sub(r"\s+please$", "", t)
    t = re.sub(r"\s+for me$", "", t)
    return re.sub(r"\s+", " ", t).strip()


def _n(s: str) -> float:
    return float(_NUM_WORDS[s]) if s in _NUM_WORDS else float(s)


def _duration(m, base=1) -> int:
    g = m.groups()[base - 1:base + 3]
    secs = _n(g[0]) * _UNITS[g[1]]
    if g[2] and g[3]:
        secs += _n(g[2]) * _UNITS[g[3]]
    return int(round(secs))


def _setting(name, value):
    return ("change_setting", {"setting": name, "value": value})


def parse(text: str, resolve_app=None):
    """-> (tool_name, input) or None. resolve_app(name) -> App|None decides whether "open X" is an app."""
    t = normalise(text)
    if not t:
        return None

    # ---- timers
    m = (re.fullmatch(rf"(?:set|start|create|make)?\s*(?:a |an )?timer (?:for |of )?{_DUR}(?: (?:called|named|for) (.+))?", t)
         or re.fullmatch(rf"(?:set|start|create|make)?\s*(?:a |an )?{_DUR} timer(?: (?:called|named|for) (.+))?", t))
    if m:
        g = m.groups()
        secs = _duration(m)
        label = g[4] if len(g) > 4 and g[4] else ""
        return ("set_timer", {"seconds": secs, "label": label} if label else {"seconds": secs})
    m = re.fullmatch(rf"remind me in {_DUR} to (.+)", t)
    if m:
        return ("set_timer", {"seconds": _duration(m), "label": m.group(5)})

    # ---- volume
    if re.fullmatch(r"(?:turn |set )?(?:the )?(?:volume|sound) up|(?:turn |crank )up (?:the )?(?:volume|sound)|louder|"
                    r"(?:increase|raise) (?:the )?(?:volume|sound)", t):
        return _setting("volume", "up")
    if re.fullmatch(r"(?:turn |set )?(?:the )?(?:volume|sound) down|turn down (?:the )?(?:volume|sound)|quieter|softer|"
                    r"(?:decrease|lower|reduce) (?:the )?(?:volume|sound)", t):
        return _setting("volume", "down")
    m = re.fullmatch(r"(?:set |change |turn )?(?:the )?(?:volume|sound)(?: level)? (?:to |at )?(\d{1,3}) ?(?:%|percent)?", t)
    if m and int(m.group(1)) <= 100:
        return _setting("volume", m.group(1))
    if re.fullmatch(r"mute(?: (?:the )?(?:sound|volume|audio|speakers?|computer|mac))?|(?:turn |switch )?(?:the )?(?:sound|audio) off", t):
        return _setting("volume", "mute")
    if re.fullmatch(r"unmute(?: (?:the )?(?:sound|volume|audio|speakers?|computer|mac))?|(?:turn |switch )?(?:the )?(?:sound|audio) (?:back )?on", t):
        return _setting("volume", "unmute")

    # ---- brightness
    if re.fullmatch(r"(?:turn |set )?(?:the )?(?:brightness|screen) up|turn up (?:the )?brightness|brighter|"
                    r"(?:make (?:the )?screen |make it )brighter|(?:increase|raise) (?:the )?brightness", t):
        return _setting("brightness", "up")
    if re.fullmatch(r"(?:turn |set )?(?:the )?(?:brightness|screen) down|turn down (?:the )?brightness|dimmer|dim (?:the )?screen|"
                    r"(?:make (?:the )?screen |make it )(?:dimmer|darker)|(?:decrease|lower|reduce) (?:the )?brightness", t):
        return _setting("brightness", "down")
    m = re.fullmatch(r"(?:set |change |turn )?(?:the )?(?:screen )?brightness (?:to |at )?(\d{1,3}) ?(?:%|percent)?", t)
    if m and int(m.group(1)) <= 100:
        return _setting("brightness", m.group(1))

    # ---- appearance
    if re.fullmatch(rf"(?:turn |switch )?{_ON} dark mode|(?:turn |switch )?dark mode {_ON}|(?:switch |change |go )?to dark mode|"
                    r"(?:use |go )?dark mode|(?:turn |switch )?(?:off|disable) light mode|light mode off", t):
        return _setting("dark_mode", "on")
    if re.fullmatch(rf"(?:turn |switch )?{_OFF} dark mode|(?:turn |switch )?dark mode {_OFF}|(?:switch |change |go )?to light mode|"
                    r"(?:use |go )?light mode|(?:turn |switch )?(?:on|enable) light mode|light mode on", t):
        return _setting("dark_mode", "off")

    # ---- radios
    for rx, name in ((_WIFI, "wifi"), (_BT, "bluetooth")):
        if re.fullmatch(rf"(?:turn |switch )?{_ON} (?:the )?{rx}|(?:turn |switch )?(?:the )?{rx} {_ON}|(?:connect|reconnect) {rx}", t):
            return _setting(name, "on")
        if re.fullmatch(rf"(?:turn |switch )?{_OFF} (?:the )?{rx}|(?:turn |switch )?(?:the )?{rx} {_OFF}|disconnect {rx}", t):
            return _setting(name, "off")

    # ---- open <app>: only when it resolves to exactly one installed app
    m = re.fullmatch(r"(?:open|launch|start|run|show) (?:up )?(?:the )?(.+?)(?: app| application)?", t)
    if m and resolve_app is not None:
        app = resolve_app(m.group(1))
        if app is not None:
            return ("open_app", {"name": app.name})
    return None
