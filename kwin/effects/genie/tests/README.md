genie-fixtures.json: genieMesh()/geniePhases() output of Raphael Salaja's MIT-licensed port of the macOS Dock's
Genie function (github.com/raphaelsalaja/raphaelsalaja, packages/springboard/src/genie/mesh.ts, Nov 2026),
run with node for 6 window/tile layouts (Dock bottom, left, right, top) x 9 progress values.
Regenerate: copy mesh.ts next to a geometry.ts exporting `type Rect = {x,y,width,height}` and run a script that
prints `[{window, icon, edge, progress, columns, rows, points, bent, poured}]` (~/.cache/shelf-dev/motion4/refs/ts/gen.ts).
