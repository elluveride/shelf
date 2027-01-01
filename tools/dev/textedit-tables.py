#!/usr/bin/env python3
"""TextEdit: lists, a table and the ruler with real keys; two captures, then the file is read back. Run like textedit-e2e.py."""
import os, subprocess, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import uidrive as ui
home = Path(os.environ["HOME"]); assert ".cache" in str(home) or "/tmp" in str(home)
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", QT_FORCE_STDERR_LOGGING="1")
subprocess.run(["kscreen-doctor", "output.1.scale.2"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); time.sleep(1.5)
docs = home / "Documents"; docs.mkdir(exist_ok=True, parents=True); f = docs / "Season.rtf"
edge = "".join("\\clbrdr%s\\brdrs\\brdrw20\\brdrcf2" % s for s in "tlbr") + "\\clpadl100\\clpadr100"
row = lambda a, b, c, head=False: "\\trowd\\trgaph108\\trleft0 " + "".join(edge + ("\\clcbpat3" if head else "") + "\\cellx%d" % x for x in (3200, 5600, 8000)) + "".join("\\pard\\intbl %s\\cell " % t for t in (a, b, c)) + "\\row\n"
f.write_text("{\\rtf1\\ansi{\\fonttbl{\\f0 Helvetica;}}{\\colortbl;\\red0\\green0\\blue0;\\red170\\green170\\blue170;\\red226\\green236\\blue250;}"
  "{\\*\\listtable{\\list\\listtemplateid1\\listhybrid{\\listlevel\\levelnfc23{\\leveltext\\'01\\u8226 ?;}{\\levelnumbers;}}{\\listlevel\\levelnfc0{\\leveltext\\'02\\'01.;}{\\levelnumbers\\'01;}}\\listid1}}{\\*\\listoverridetable{\\listoverride\\listid1\\listoverridecount0\\ls1}}"
  "\\f0\\fs36\\b Season\\b0\\fs24\\par\n" + row("{\\b Race}", "{\\b Date}", "{\\b Goal}", True) + row("Home meet", "12 March", "4:32") + row("County", "2 May", "4:25") +
  "\\pard\\par\\pard\\li720\\fi-720\\ls1\\ilvl0 Bring\\par\\pard\\li1440\\fi-1440\\ls1\\ilvl1 spikes\\par water\\par\\pard\\li720\\fi-720\\ls1\\ilvl0 Warm up early\\par\\pard\\li360\\fi360 An indented line.}")
before = f.read_bytes()
log = open(f"{ui.OUT}/textedit.log", "w")
p = subprocess.Popen(["shelf-textedit", str(f)], stderr=log, stdout=log); ui.hold_pointer()
g = [int(v) for v in ui.window("Season.rtf")]; time.sleep(1.5)
ui.check("looking changed nothing", f.read_bytes() == before)
ui.click(g[0] + 80, g[1] + 152); ui.type_text("x"); ui.key(ui.TAB); ui.type_text("june")
time.sleep(0.5)
from PIL import Image
def shot(n):
    q = ui.capture(n); im = Image.open(q); im.crop((2*g[0]-40, 2*g[1]-40, 2*(g[0]+g[2])+40, 2*(g[1]+g[3])+120)).save(q)
shot("textedit-table")
ui.click(g[0] + (474 + 23), g[1] + 50, 1); shot("textedit-list-menu"); ui.key(ui.ESC)
time.sleep(3)
text = f.read_text()
ui.check("the cell typed in is in the file", "june" in text and text.count("\\row\n") == 3 and "\\brdrw20" in text, text[-600:])
p.terminate(); p.wait(8)
ui.finish()
