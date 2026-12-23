#!/usr/bin/env python3
"""A window for trying screen awareness in the nested harness: some text, and with --password a password field.
    SHOT_APP_CMD="python3 tools/dev/screen-app.py [--password]" tools/dev/kwin-shot.sh ... dark-run-screen"""
import sys

import gi

gi.require_version("Gtk", "3.0")
from gi.repository import Gtk  # noqa: E402

win = Gtk.Window(title="Training Plan")
win.set_default_size(620, 420)
box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=12, margin=24)
box.add(Gtk.Label(label="Week 12: tempo run Tuesday, 6 x 800 m Thursday, long run Sunday.", xalign=0))
view = Gtk.TextView()
view.get_buffer().set_text("Notes: spikes for strides, sleep before the race.")
box.add(view)
if "--password" in sys.argv:
    entry = Gtk.Entry(visibility=False, input_purpose=Gtk.InputPurpose.PASSWORD)
    entry.set_text("harness-password")
    box.add(entry)
win.add(box)
win.connect("destroy", Gtk.main_quit)
win.show_all()
Gtk.main()
