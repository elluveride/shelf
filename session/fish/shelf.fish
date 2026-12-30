# Shelf terminal setup for fish: riced fastfetch on every new interactive terminal shell, plus a prompt.
# Installed to share/fish/vendor_conf.d/shelf.fish. Fish reads it before ~/.config/fish, so the user's own
# config always wins, and nothing in ~/.config/fish is created or modified.
#
# Active only inside Shelf:
#   SHELF_TERMINAL=1                      (set by Shelf's Terminal app), or
#   XDG_CURRENT_DESKTOP containing "Shelf", or
#   SHELF_SESSION=1 with XDG_SESSION_DESKTOP=shelf  (what startshelf exports; XDG_CURRENT_DESKTOP stays KDE)
# Hyprland/Plasma terminals, scripts, `fish -c`, and other non-interactive shells are untouched.
# Opt out per shell with SHELF_NO_FASTFETCH=1.

status is-interactive; or return

if not test "$SHELF_TERMINAL" = 1
    and not string match -qi -- '*shelf*' "$XDG_CURRENT_DESKTOP"
    and not begin; test "$SHELF_SESSION" = 1; and test "$XDG_SESSION_DESKTOP" = shelf; end
    return
end
# A Hyprland session never gets Shelf's look, even if a stale SHELF_SESSION leaked into its environment.
if set -q HYPRLAND_INSTANCE_SIGNATURE; and not test "$SHELF_TERMINAL" = 1
    return
end

# share/fish/vendor_conf.d/shelf.fish -> share/shelf/fastfetch (works for /usr and /usr/local prefixes)
set -l __shelf_ff (path resolve (path dirname (status current-filename))/../../shelf/fastfetch)

# --- fastfetch on terminal launch ---------------------------------------------------------------
# Logo: inside Shelf Terminal (Konsole's part: iTerm2 inline images) a crisp image rendered from the Apple logo SVG
# in the owner's asset pack, cached as a PNG sized to the info block; anywhere else (or without the SVG) the
# apple.txt block art.
function __shelf_ff_image_logo --description 'Print "PNG COLUMNS" for the image logo, or nothing'
    # SHELF_TERM_CELL = logical px per cell, e.g. 7x13 (Shelf Terminal's profile environment)
    set -l cell (string split x -- "$SHELF_TERM_CELL")
    test (count $cell) = 2; or return 1
    string match -qr '^[1-9][0-9]*$' -- $cell[1] $cell[2]; or return 1
    # Lines in the info block: title, separator and 8 modules (session/fastfetch/config.jsonc; tools/tests checks it)
    set -l lines 10
    set -l data $XDG_DATA_HOME
    test -n "$data"; or set data ~/.local/share
    set -l svg
    for f in $data/shelf/apple-assets/cursors-logo/branding/apple-logo.svg $data/shelf/apple-assets/raw/branding/apple-logo.svg
        if test -r $f
            set svg $f
            break
        end
    end
    test -n "$svg"; or return 1
    # Fill: white (Dark appearance). Shelf Terminal's Light profile exports its text colour instead, since a white
    # logo vanishes on Terminal's white background.
    set -l fill ffffff
    string match -qr '^#[0-9a-fA-F]{6}$' -- "$SHELF_TERM_LOGO_COLOR"; and set fill (string sub -s 2 -- $SHELF_TERM_LOGO_COLOR)
    set -l cache $XDG_CACHE_HOME
    test -n "$cache"; or set cache ~/.cache
    set -l png $cache/shelf/fastfetch/apple-logo-$cell[1]x$cell[2]x$lines-$fill.png
    # Rendered once per cell size and colour; again only when the SVG changes (newer than the PNG).
    if not test -s $png -a -s $png.cols; or test $svg -nt $png
        command -q rsvg-convert; or return 1
        # Aspect ratio from the viewBox (else width/height)
        set -l box (string match -rg 'viewBox="\s*[-0-9.]+[\s,]+[-0-9.]+[\s,]+([0-9.]+)[\s,]+([0-9.]+)\s*"' < $svg)
        test (count $box) = 2; or set box (string match -rg '<svg[^>]*\swidth="([0-9.]+)(?:px)?"[^>]*\sheight="([0-9.]+)(?:px)?"' < $svg)
        test (count $box) = 2; or return 1
        set -l h (math "$lines * $cell[2]")
        set -l w (math "round($h * $box[1] / $box[2])")
        set -l cols (math "ceil($w / $cell[1])")
        mkdir -p (path dirname $png); or return 1
        # $fill on transparent, the logo $h px tall at the left of a canvas of exactly cols x lines cells, so the
        # terminal draws it 1:1 (Konsole scales an inline image to the cells it is given).
        set -l css $png.css
        printf '* { fill: #%s !important; stroke: none !important; }\n' $fill > $css
        rsvg-convert --stylesheet $css -w $w -h $h --page-width (math "$cols * $cell[1]") --page-height $h \
            --left 0 --top 0 -f png -o $png.tmp $svg 2>/dev/null; or begin; rm -f $png.tmp $css; return 1; end
        rm -f $css
        mv -f $png.tmp $png; and echo $cols > $png.cols; or return 1
    end
    read -l cols < $png.cols
    echo $png $cols
end

# config.jsonc leaves out integrated graphics, for a computer that has a graphics card beside them. Where they are all there is (most
# laptops), that line said "GPUs found but all hidden" in red.
function __shelf_ff_config --description 'Print the fastfetch configuration for this computer'
    set -l pci /sys/bus/pci/devices
    set -q SHELF_PCI; and set pci $SHELF_PCI   # tests
    set -l cards 0
    for f in $pci/*/class
        string match -q '0x03*' < $f; and set cards (math $cards + 1)
    end
    if test $cards -gt 1
        string match -rv '^\s*//' < $argv[1]
    else
        string match -rv '^\s*//' < $argv[1] | string replace '"hideType": "integrated"' '"hideType": "none"'
    end
end

if not set -q SHELF_NO_FASTFETCH
    and isatty stdout
    and test "$TERM" != dumb
    and command -q fastfetch
    and test -r $__shelf_ff/config.jsonc
    set -l __shelf_logo --logo $__shelf_ff/apple.txt
    set -l __shelf_look
    if test "$TERM_PROGRAM" = Shelf_Terminal
        # Light appearance: the block art in the text colour too (config.jsonc's bright white is for dark backgrounds)
        if string match -qr '^#[0-9a-fA-F]{6}$' -- "$SHELF_TERM_LOGO_COLOR"; and test "$SHELF_TERM_LOGO_COLOR" != '#ffffff'
            set -l rgb (string sub -s 2 -- $SHELF_TERM_LOGO_COLOR | string match -ra '..')
            set -a __shelf_look --logo-color-1 "38;2;"(math 0x$rgb[1])";"(math 0x$rgb[2])";"(math 0x$rgb[3])
            # and the values: config.jsonc's whites can't be read on a light background, so the default text colour
            set -a __shelf_look --color-output 39
        end
        set -l img (__shelf_ff_image_logo | string split ' ')
        if test (count $img) = 2
            # 2 cells left like the text logo; 2 to the info (+ the PNG's sub-cell slack = a 2-3 cell gap)
            set __shelf_logo --logo-type iterm --logo $img[1] --logo-width $img[2] --logo-height 10 \
                --logo-padding-top 0 --logo-padding-left 2 --logo-padding-right 2
        end
    end
    __shelf_ff_config $__shelf_ff/config.jsonc | fastfetch -c - $__shelf_logo $__shelf_look
    # A distribution's greeting may run a plain fastfetch as well (CachyOS does). Twice is too much, and its wide logo wraps in 80
    # columns: until the first prompt a fastfetch without options, called by the greeting, has been answered already.
    function fastfetch --wraps fastfetch
        if test (count $argv) = 0; and string match -q '*fish_greeting*' (status stack-trace)
            return
        end
        command fastfetch $argv
    end
    function __shelf_ff_greeted --on-event fish_prompt
        functions -e fastfetch __shelf_ff_greeted
    end
end
functions -e __shelf_ff_image_logo

# --- greeting + prompt (only where the user hasn't written their own) -------------------------------
set -l __shelf_fn $__fish_config_dir/functions

if not test -e $__shelf_fn/fish_greeting.fish
    function fish_greeting
        # fastfetch is the greeting
    end
end

if not test -e $__shelf_fn/fish_prompt.fish
    function fish_prompt --description 'Shelf prompt: user@host  ~/dir  branch  ›'
        set -l last $status
        set -l arrow (set_color --bold 30d158)
        if test $last -ne 0
            set arrow (set_color --bold ff453a)"$last "
        end
        set -l vcs (fish_vcs_prompt '%s' 2>/dev/null)
        test -n "$vcs"; and set vcs ' '(set_color bf5af2)$vcs(set_color normal)
        printf '%s%s%s %s%s%s%s %s›%s ' \
            (set_color 8e8e93) $USER@(prompt_hostname) (set_color normal) \
            (set_color --bold 0a84ff) (prompt_pwd) (set_color normal) \
            "$vcs" $arrow (set_color normal)
    end
end

if not test -e $__shelf_fn/fish_right_prompt.fish
    function fish_right_prompt --description 'Shelf right prompt: last command duration'
        if test -n "$CMD_DURATION"; and test "$CMD_DURATION" -ge 2000
            set_color 636366
            printf '%.1fs' (math $CMD_DURATION / 1000)
            set_color normal
        end
    end
end
