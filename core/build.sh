#!/bin/sh
# Builds the player core: mpv with the filter of this folder. Run it in Git Bash.
# See README.md for the tools it needs. "sh core/build.sh setup" once in the beginning.
set -e
CORE=$(cd "$(dirname "$0")" && pwd -W)
T=${TOOLCHAIN:-$(dirname "$CORE")/build/toolchain}
clean() {  # our own MSYS2, apart from the environment of the user
    env -i SYSTEMROOT="C:\\Windows" WINDIR="C:\\Windows" COMSPEC="C:\\Windows\\System32\\cmd.exe" PATH=/usr/bin HOME=/home/build \
        TMP=/tmp TEMP=/tmp MSYSTEM=UCRT64 CHERE_INVOKING=1 LANG=C.UTF-8 MSYS2_PATH_TYPE=strict "$T/msys64/usr/bin/bash.exe" -lc "$1"
}
export GIT_CEILING_DIRECTORIES="$T"  # not a part of the repository around it
apply() { git -C "$T/mpv-src" apply --ignore-whitespace "$@" "$CORE/mpv/mpv.patch"; }
apply --reverse --check 2>/dev/null || apply  # unless it is there already
F=$T/mpv-src/video/filter
for f in "$CORE"/mpv/vf_*; do cmp -s "$f" "$F/$(basename "$f")" || cp "$f" "$F/"; done
cmp -s "$CORE/ai/moonlit_ai.h" "$F/vf_fruc_ai.h" || cp "$CORE/ai/moonlit_ai.h" "$F/vf_fruc_ai.h"
[ "$F/vf_degrain_shaders.h" -nt "$F/vf_fruc.hlsl" ] && [ "$F/vf_degrain_shaders.h" -nt "$F/vf_degrain.hlsl" ] || python "$F/vf_fruc_shaders.py"
[ "$1" = setup ] && clean "export PKG_CONFIG_PATH='$(cygpath "$T")/ffmpeg/lib/pkgconfig'; meson setup '$T/mpv-build' '$T/mpv-src' --buildtype=release -Dgpl=false -Dlibmpv=true -Dcplayer=true \
    -Dd3d11=enabled -Dd3d-hwaccel=enabled -Dvulkan=disabled -Dgl=disabled -Dlua=disabled -Dmanpage-build=disabled -Dhtml-build=disabled -Db_lto=false"
clean "ninja -C '$T/mpv-build'" > "$T/build.log" 2>&1 || { grep -A5 "error:\|undefined" "$T/build.log" | head -50; exit 1; }
grep -A5 "vf_\(fruc\|degrain\).*warning:" "$T/build.log" || true
tail -1 "$T/build.log" | cut -c1-120
# Only for tools/feature_check.py.
[ -f "$CORE/../tools/lost/lost.c" ] || exit 0
LOST=$(cygpath -m "$CORE/../tools/lost/lost.c")
[ "$T/lost.dll" -nt "$LOST" ] || clean "gcc -O2 -shared -I '$T/mpv-src/include' '$LOST' -o '$T/lost.dll'"
