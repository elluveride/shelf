#!/bin/bash
# Build and install every Shelf package in dependency order (IDEA.md 9.4 step 2).
set -euo pipefail
cd "$(dirname "$0")/shelf"
makepkg -sfi --cleanbuild "$@"
cat <<'EOF'

Installed. Next:
  shelf-assets import ~/apple-assets && shelf-assets check
  Log out and pick "Shelf" at the login screen. Plasma and Hyprland sessions are unchanged.
EOF
