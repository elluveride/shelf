#!/usr/bin/env python3
"""Quick Look on Word, Excel and PowerPoint files, and on a broken one, in a nested session. Run like textedit-e2e.py:
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir>
  SHOT_APP_CMD='python3 tools/dev/quicklook-office-e2e.py light' SHOT_APP_WAIT=120 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT light-run-office"""
import os
import subprocess
import sys
import time
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import uidrive as ui  # noqa: E402

mode = sys.argv[1] if len(sys.argv) > 1 else "light"
home = Path(os.environ["HOME"])
assert ".cache" in str(home) or "/tmp" in str(home), "only in the harness's throwaway home"
docs = home / "Documents"
docs.mkdir(parents=True, exist_ok=True)
REL = 'xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships"'
W = 'xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main"'


def pack(name, parts):
    with zipfile.ZipFile(docs / name, "w", zipfile.ZIP_DEFLATED) as z:
        for k, v in parts.items():
            z.writestr(k, '<?xml version="1.0" encoding="UTF-8"?>\n' + v)


def rels(targets):
    return "<Relationships>" + "".join(f'<Relationship Id="r{i}" Target="{t}"/>' for i, t in enumerate(targets)) + "</Relationships>"


def par(text, style="", run="", num=False):
    return (f'<w:p><w:pPr>{f"""<w:pStyle w:val="{style}"/>""" if style else ""}{"<w:numPr><w:ilvl w:val=" + chr(34) + "0" + chr(34) + "/></w:numPr>" if num else ""}</w:pPr>'
            f'<w:r><w:rPr>{run}</w:rPr><w:t xml:space="preserve">{text}</w:t></w:r></w:p>')


def table(rows):
    return "<w:tbl>" + "".join("<w:tr>" + "".join(f"<w:tc>{par(c, run='<w:b/>' if i == 0 else '')}</w:tc>" for c in r) + "</w:tr>" for i, r in enumerate(rows)) + "</w:tbl>"


pack("Season Plan.docx", {
    "word/styles.xml": f'<w:styles {W}><w:style w:styleId="T"><w:name w:val="Title"/></w:style><w:style w:styleId="H"><w:name w:val="heading 2"/></w:style></w:styles>',
    "word/document.xml": f"<w:document {W}><w:body>" + par("Track Season Plan", "T")
    + par("The first meet is in March. Until then the week has two hard days, one long run and easy running around them.")
    + par("Workouts", "H") + par("6 x 800 m at 5K pace, 2 min rest", num=True) + par("Tempo run, 25 minutes", num=True) + par("Hills, then strides", num=True)
    + par("Splits", "H") + table([["Leg", "Runner", "Time"], ["1", "Sam", "2:04.1"], ["2", "Alex", "2:02.8"], ["3", "Jo", "2:05.3"]])
    + par("Bring spikes.", run="<w:i/>") + "</w:body></w:document>"})
rows = [("Date", "Workout", "Miles", "Pace", "Done")] + [(46000 + i, ("Easy", "Tempo", "Long run", "Hills")[i % 4], 3 + i % 7 + 0.25, 0.0048 + i / 1e5, 1 - i % 3 // 2) for i in range(40)]
cells = "".join(f'<row r="{r}">' + "".join(
    f'<c r="{"ABCDE"[c]}{r}" t="inlineStr"><is><t>{v}</t></is></c>' if isinstance(v, str) else f'<c r="{"ABCDE"[c]}{r}" s="{(1, 0, 2, 3, 0)[c]}"{" t=" + chr(34) + "b" + chr(34) if c == 4 else ""}><v>{v}</v></c>'
    for c, v in enumerate(row)) + "</row>" for r, row in enumerate(rows, 1))
pack("Training Log.xlsx", {
    "xl/workbook.xml": f'<workbook {REL}><sheets><sheet name="Log" r:id="r0"/><sheet name="Totals" r:id="r1"/></sheets></workbook>',
    "xl/_rels/workbook.xml.rels": rels(["worksheets/sheet1.xml", "worksheets/sheet2.xml"]),
    "xl/styles.xml": '<styleSheet><cellXfs><xf numFmtId="0"/><xf numFmtId="14"/><xf numFmtId="2"/><xf numFmtId="45"/></cellXfs></styleSheet>',
    "xl/worksheets/sheet1.xml": f"<worksheet><sheetData>{cells}</sheetData></worksheet>",
    "xl/worksheets/sheet2.xml": '<worksheet><sheetData><row r="1"><c r="A1" t="str"><v>Miles</v></c><c r="B1" s="2"><v>248.5</v></c></row></sheetData></worksheet>'})
slide = lambda title, lines: ('<p:sld xmlns:p="p" xmlns:a="a"><p:sp><p:nvPr><p:ph type="title"/></p:nvPr><a:p><a:r><a:t>' + title + "</a:t></a:r></a:p></p:sp>"
                              '<p:sp><p:nvPr><p:ph idx="1"/></p:nvPr>' + "".join(f"<a:p><a:r><a:t>{t}</a:t></a:r></a:p>" for t in lines) + "</p:sp></p:sld>")
pack("Physics Talk.pptx", {
    "ppt/presentation.xml": f'<p:presentation xmlns:p="p" {REL}><p:sldIdLst><p:sldId r:id="r0"/><p:sldId r:id="r1"/></p:sldIdLst></p:presentation>',
    "ppt/_rels/presentation.xml.rels": rels(["slides/slide1.xml", "slides/slide2.xml"]),
    "ppt/slides/slide1.xml": slide("Projectile Motion", ["Range depends on speed and angle", "Air resistance is left out", "Measured with a phone camera"]),
    "ppt/slides/slide2.xml": slide("Results", ["45 degrees went farthest", "Error: 4 percent"])})
(docs / "Broken.docx").write_bytes(b"PK\x03\x04 not a document")

log = open(f"{ui.OUT}/office-{mode}.log", "w")
service = subprocess.Popen([f"{ui.BUILD}/bin/shelf-quicklook", "--service", f"--{mode}"], stdout=log, stderr=log)


def bus(*a):
    return subprocess.run(["busctl", "--user", f"--address={os.environ['DBUS_SESSION_BUS_ADDRESS']}", *a], capture_output=True, text=True).stdout


def visible():
    return "true" in bus("get-property", "org.shelf.QuickLook1", "/QuickLook", "org.shelf.QuickLook1", "Visible")


ui.hold_pointer()
time.sleep(3)
for name in ("Season Plan.docx", "Training Log.xlsx", "Physics Talk.pptx", "Broken.docx"):
    bus("call", "org.shelf.QuickLook1", "/QuickLook", "org.shelf.QuickLook1", "Show", "asi", "1", (docs / name).as_uri(), "0")
    time.sleep(2.5)
    g = ui.window("quicklook", 5)
    ui.check(f"{name}: panel", g is not None and visible(), g)
    first = ui.capture(f"office-{name.split('.')[0].lower().replace(' ', '-')}-{mode}")
    if name.endswith(".xlsx") and g:
        ui.click(g[0] + 88, g[1] + 52)
        ui.move(g[0] + 200, g[1] + 20)
        second = ui.capture(f"office-second-sheet-{mode}")
        ui.check("the second sheet's tab shows it", open(first, "rb").read() != open(second, "rb").read())
    elif g:
        ui.click(g[0] + g[2] / 2, g[1] + g[3] - 60)
    ui.key(ui.ESC, 1)
    ui.check(f"{name}: Esc closes it", not visible(), ui.active_window())
service.terminate()
bad = [x for x in open(f"{ui.OUT}/office-{mode}.log").read().splitlines() if "Error" in x or "Unable to assign" in x or "qrc:" in x]
ui.check("no QML errors", not bad, bad[:5])
ui.finish()
