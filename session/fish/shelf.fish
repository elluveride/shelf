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
if not set -q SHELF_NO_FASTFETCH
    and isatty stdout
    and test "$TERM" != dumb
    and command -q fastfetch
    and test -r $__shelf_ff/config.jsonc
    fastfetch -c $__shelf_ff/config.jsonc --logo $__shelf_ff/apple.txt
end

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
