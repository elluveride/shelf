# SPEC: macOS 26/27 widgets + widget gallery (for Shelf)

Measured on 27-gg-widget-gallery-edit.png and 27-gg-nc-widgets.png (clean @2x of a 1408x881 pt screen; values below in pt).
Behaviour from Apple Support mac-help mchl52be5da5 (macOS 26). See SOURCES.txt.

## Widget sizes and desktop grid
- Small 164x164, medium 344x164 (2x1), large 344x344 (2x2), extra large 704x344 (4x2). Gap 16 (344 = 2*164 + 16).
- Desktop widgets start 16 from the left screen edge and 18 under the 28 pt Golden Gate menu bar (card top y = 46).
- Placement snaps to a grid of (164 + 16) pitch from that origin; widgets align to each other's edges. Overlaps are not allowed:
  a dropped widget takes the nearest free cell block.
- Card radius ~22 (Shelf token widgetRadius). In the light 'Default' widget style the calendar is a white card, weather a
  blue gradient. Shelf keeps its dimmed wallpaper-tint card (macOS "Dim widgets on desktop: Automatically" monochrome state).

## Entering edit mode
- Desktop: Control-click (right-click) the wallpaper -> menu item "Edit Widgets…" (Finder desktop menu: New Folder,
  Get Info, Change Wallpaper…, Edit Widgets…, Use Stacks, Sort By, Clean Up, Show View Options).
- Notification Center: a small grey capsule "Edit Widgets" (~88x22, footnote text) centred under the last widget, with a
  separate 22 pt circular X beside it (ref 09 at y ~635).
- Widget Control-click menu: Small / Medium / Large / Extra Large (current one checked; only sizes the kind supports),
  Edit "<name>"…, Remove Widget, separator, Edit Widgets….

## Edit mode on the desktop
- Every widget gets a Remove badge: a 20 pt light-grey disc (~#c8c8c8 with a darker rim) with a 9.5 pt x 1 pt dark minus,
  centred 6 pt inside the widget's top-left corner (so it overhangs the corner by ~4 pt).
- Widgets can be dragged; they snap to the grid on release.
- Desktop is dimmed slightly behind the sheet (Shelf: token metrics.widgets.editDim; windows are hidden in macOS).
  The refs are not conclusive about the amount (different wallpaper times of day), so keep it subtle.

## Gallery sheet
- Bottom sheet, horizontally centred, 1028 wide (x 190..1217), top at 329, running off the bottom of the screen (over the
  Dock); top corners radius ~22. Liquid Glass material: light, very translucent, wallpaper colour blooms through.
- Left sidebar 240 wide, ended by a 1 px separator. Search field at top: 204x32 capsule at (18, 18) in the sheet, magnifier
  glyph + "Search Widgets" placeholder, blue focus ring. Rows below at 40 pt pitch starting 68 in: 24 pt app icon at x 34,
  label 13 pt at x 54. First row "All Widgets" (grid glyph). Selected row = rounded rect (radius 8) grey fill 210 wide.
  Categories are apps (Batteries, Calendar, Clock, Contacts, Find My, Home, Journal, News, Notes, Photos, ...).
- Content (x 261..1007 in the sheet): "All Widgets" shows a 172 tall intro card ("Widgets on Desktop", 15 pt bold title +
  13 pt body), then the section header "Suggestions" (13 pt semibold, secondary) then a dense grid of previews at ~0.69
  scale (small 113, medium 236x113, large 236x236, gap 11). A category shows its header (app name) and each preview with a
  bold title + 2-line grey description under it, sizes side by side.
- Footer bar 52 tall: "Drag a widget to place it on the desktop…" (13 pt semibold) at x 20, and a blue capsule "Done"
  button 82x27 at the right (20 in from the right edge).

## Adding / removing
- Click a preview (or its + badge) = add at the first free grid spot (desktop) or append (NC, when opened from NC).
- Drag a preview out of the sheet onto the desktop = add at the drop point (snapped). Dragging to the top-right corner
  adds it to Notification Center.
- Remove badge or Control-click > Remove Widget removes it. NC: drag up/down to reorder.
- Done (bottom-right) or Escape leaves edit mode; all changes persist.
