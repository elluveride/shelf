#!/bin/bash
# Choosing Spotify as Shelf's Music app, from the Setup Assistant's question to None in System Settings, in the nested KWin and with
# real clicks (music-services.py). Nothing real is installed: "flathub" is a repository made here, in a Flatpak user installation of
# its own, and com.spotify.Client is an empty app of that name; its window is shelf-keycatcher, its player shell/tests/fake-mpris.py.
#   tools/dev/music-services.sh <build-dir> <out-dir> [dark|light]      reads OUT/<mode>/run-*.log for RESULT
set -eu
BUILD=$(realpath "$1"); OUT=$(realpath -m "$2"); MODE=${3:-dark}
HERE=$(cd "$(dirname "$(realpath "$0")")" && pwd)
rm -rf "$OUT/$MODE-flatpak"; mkdir -p "$OUT/$MODE-flatpak/bin"; F="$OUT/$MODE-flatpak"
export FLATPAK_USER_DIR="$F/user" FLATPAK_SYSTEM_DIR="$F/system" FLATPAK_CONFIG_DIR="$F/etc" FLATPAK_SYSTEM_CACHE_DIR="$F/system-cache"
arch=$(flatpak --default-arch); id=com.spotify.Client; platform=org.shelf.TestPlatform
mkdir -p "$F/rt/files" "$F/rt/usr" "$F/app/files/bin" "$F/app/export/share/applications"
printf '[Runtime]\nname=%s\nruntime=%s/%s/1\nsdk=%s/%s/1\n' $platform $platform "$arch" $platform "$arch" > "$F/rt/metadata"
printf '[Application]\nname=%s\nruntime=%s/%s/1\nsdk=%s/%s/1\ncommand=spotify\n' $id $platform "$arch" $platform "$arch" > "$F/app/metadata"
printf '#!/bin/sh\n' > "$F/app/files/bin/spotify"; chmod +x "$F/app/files/bin/spotify"
head -c 400000000 /dev/urandom > "$F/app/files/filler"      # so that the progress bar can be seen
printf '[Desktop Entry]\nType=Application\nName=Spotify\nGenericName=Music Player\nExec=spotify %%U\nIcon=com.spotify.Client\nStartupWMClass=spotify\nMimeType=x-scheme-handler/spotify;\nCategories=Audio;Music;Player;AudioVideo;\n' \
  > "$F/app/export/share/applications/$id.desktop"
flatpak build-export --runtime "$F/repo" "$F/rt" 1 > "$F/log"
flatpak build-export "$F/repo" "$F/app" stable >> "$F/log"
flatpak remote-add --user --no-gpg-verify flathub "file://$F/repo"
# `flatpak run` of the empty app is the stand-in; everything else is the real program on the installation above
cat > "$F/bin/flatpak" <<RUN
#!/bin/bash
echo "flatpak \$*" >> "$F/calls"
if [ "\$1 \$2" = "run $id" ]; then
  python3 "$HERE/../../shell/tests/fake-mpris.py" --name spotify --identity Spotify --desktop spotify --track "Midnight City|M83|Hurry Up, We're Dreaming" --track "Wait|M83|LP" > "$F/player" 2>&1 < <(sleep 600) &
  exec "$BUILD/bin/shelf-keycatcher" --app-id spotify --title "Spotify Premium"
fi
exec /usr/bin/flatpak "\$@"
RUN
chmod +x "$F/bin/flatpak"; : > "$F/calls"
for t in keycatcher fakeinput; do [ -x "$BUILD/bin/shelf-$t" ] || bash "$HERE/$t/build.sh" "$BUILD/bin/shelf-$t" > /dev/null; done
export PATH="$F/bin:$OUT/$MODE/prefix/bin:$PATH" MUSIC_FLATPAK="$F" UIDRIVE_BUILD="$BUILD" UIDRIVE_OUT="$OUT"
export XDG_DATA_DIRS="$F/user/exports/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"
SHOT_SHELLCONF='[Dock]\npins=org.shelf.finder, org.shelf.music, org.shelf.calculator\n\n[Music]\nservice=ask\nsongBanners=true' \
SHOT_APP_CMD="python3 '$HERE/music-services.py' $MODE" SHOT_APP_WAIT=240 SHOT_APP_EXITS=1 \
  "$HERE/kwin-shot.sh" "$BUILD" "$OUT/$MODE" "$MODE-run-services" || true
grep -E '^(ok|FAIL|RESULT)|Error' "$OUT/$MODE/run-$MODE-run-services.log"
grep -q '^RESULT ok' "$OUT/$MODE/run-$MODE-run-services.log"
