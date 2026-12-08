#!/usr/bin/env python3
"""qmp.py: tiny QMP client for the Shelf test VM (stdlib only).

  qmp.py SOCK screendump OUT.png        screenshot (QEMU writes PNG directly; .ppm also works)
  qmp.py SOCK type 'text'               type text with send-key (US layout; letters, digits, common punctuation)
  qmp.py SOCK key ret|esc|tab|ctrl-alt-f2 ...   press key combos (qcodes joined by '-')
  qmp.py SOCK click X Y [W H]           absolute pointer move + left click (needs a tablet device; W/H = screen size)
  qmp.py SOCK powerdown | quit | status
"""
import json, socket, sys, time

SHIFTED = {'!': '1', '@': '2', '#': '3', '$': '4', '%': '5', '^': '6', '&': '7', '*': '8', '(': '9', ')': '0',
           '_': 'minus', '+': 'equal', '{': 'bracket_left', '}': 'bracket_right', ':': 'semicolon', '"': 'apostrophe',
           '~': 'grave_accent', '|': 'backslash', '<': 'comma', '>': 'dot', '?': 'slash'}
PLAIN = {' ': 'spc', '-': 'minus', '=': 'equal', '[': 'bracket_left', ']': 'bracket_right', ';': 'semicolon',
         "'": 'apostrophe', '`': 'grave_accent', '\\': 'backslash', ',': 'comma', '.': 'dot', '/': 'slash',
         '\n': 'ret', '\t': 'tab'}


class QMP:
    def __init__(self, path):
        self.s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.s.connect(path)
        self.f = self.s.makefile('rwb')
        self._read()  # greeting
        self.cmd('qmp_capabilities')

    def _read(self):
        while True:
            line = self.f.readline()
            if not line:
                raise RuntimeError('QMP connection closed')
            msg = json.loads(line)
            if 'event' not in msg:
                return msg

    def cmd(self, name, **args):
        self.f.write(json.dumps({'execute': name, 'arguments': args}).encode() + b'\n')
        self.f.flush()
        r = self._read()
        if 'error' in r:
            raise RuntimeError(f'{name}: {r["error"]}')
        return r.get('return')

    def keys(self, qcodes, hold=80):
        self.cmd('send-key', keys=[{'type': 'qcode', 'data': k} for k in qcodes], **{'hold-time': hold})
        time.sleep(0.06)


def char_keys(c):
    if c.isalpha():
        return (['shift', c.lower()] if c.isupper() else [c])
    if c.isdigit():
        return [c]
    if c in PLAIN:
        return [PLAIN[c]]
    if c in SHIFTED:
        return ['shift', SHIFTED[c]]
    raise ValueError(f'cannot type {c!r}')


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    q = QMP(argv[1])
    op, rest = argv[2], argv[3:]
    if op == 'screendump':
        fmt = 'png' if rest[0].endswith('.png') else 'ppm'
        q.cmd('screendump', filename=rest[0], format=fmt)
    elif op == 'type':
        for c in rest[0]:
            q.keys(char_keys(c))
    elif op == 'key':
        for combo in rest:
            q.keys(combo.split('-'))
    elif op == 'click':
        x, y = int(rest[0]), int(rest[1])
        w, h = (int(rest[2]), int(rest[3])) if len(rest) >= 4 else (1440, 900)
        ax, ay = x * 32767 // (w - 1), y * 32767 // (h - 1)
        q.cmd('input-send-event', events=[{'type': 'abs', 'data': {'axis': 'x', 'value': ax}},
                                          {'type': 'abs', 'data': {'axis': 'y', 'value': ay}}])
        time.sleep(0.1)
        for down in (True, False):
            q.cmd('input-send-event', events=[{'type': 'btn', 'data': {'button': 'left', 'down': down}}])
            time.sleep(0.08)
    elif op == 'powerdown':
        q.cmd('system_powerdown')
    elif op == 'quit':
        q.cmd('quit')
    elif op == 'status':
        print(json.dumps(q.cmd('query-status')))
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
