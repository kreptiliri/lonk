#!/bin/zsh
# Builds Lonk's hot-reload plugin: world_survey.c as a dylib. A game started with TOTK_LONK_PLUGIN=<that file> picks up
# each new build within 30 game frames, without a restart (and keeps Lonk where he is).
# usage: plugin.sh <MacNativeGames checkout> <build tree, e.g. TOTK_build/totk> [out.dylib]
set -euo pipefail
src=${1:?MacNativeGames checkout}/games/totk; tree=${2:?build tree}; out=${3:-$HOME/Library/Application Support/MacNativeGames/lonk.dylib}
for file in "$src/runtime/world_survey.c" "$src/runtime/lonk/survey.c" \
            "$tree/build/v143/runtime_tables.h" "$tree/build/v143/romfs_config.h"; do
  if [[ ! -f "$file" || ! -r "$file" ]]; then
    echo "Missing or unreadable: $file (install Lonk and build TotK 1.4.3 first)" >&2
    exit 1
  fi
done
if [[ -d "$out" || "$out" == */ ]]; then
  echo "Expected a plugin file, got a directory: $out" >&2
  exit 1
fi
mkdir -p -- "${out:h}"
tmp=$(mktemp "${out:a}.partial.XXXXXXXX")
# clang -g also leaves a debug bundle next to the temporary library.
trap 'rm -f -- "$tmp"; rm -rf -- "$tmp.dSYM"' EXIT
trap 'exit 1' HUP INT TERM
xcrun clang -std=c11 -O2 -g -Wall -Wextra -Werror -Wno-deprecated-declarations -dynamiclib -undefined dynamic_lookup \
  -DTOTK_GAME_V143=1 -DLONK_PLUGIN=1 -I"$src/third_party/d2r_gfx/gfx/nvn/include" -I"$tree/build/v143" -I"$tree/build" -I"$src/runtime" \
  "$src/runtime/world_survey.c" -o "$tmp"
codesign --force --sign - "$tmp"
mv -f -- "$tmp" "$out"   # one rename: the game never sees half a file
echo "plugin: $out"
