#!/bin/zsh
# Apply the upstream glue and install a self-contained copy of Lonk.
set -eu
repo=${1:?usage: ./apply.sh /path/to/MacNativeGames}
here=${0:A:h}
base=$(<"$here/patches/BASE_COMMIT")
head=$(git -C "$repo" rev-parse HEAD)
[[ $head == $base ]] || echo "note: checkout is at $head, the patch was made against $base"

patch="$here/patches/lonk.patch"
dest="$repo/games/totk/runtime/lonk"
install_sources=no
if [[ -e $dest || -L $dest ]]; then
    if [[ $dest -ef "$here/src" ]] || { [[ -d $dest && ! -L $dest ]] && diff -qr "$here/src" "$dest" >/dev/null; }; then
        echo "Lonk sources already installed."
    else
        echo "Refusing to overwrite $dest. Review and move it aside before retrying." >&2
        exit 1
    fi
else
    install_sources=yes
fi

if git -C "$repo" apply --check --reverse "$patch" 2>/dev/null; then
    echo "Lonk patch already applied."
else
    git -C "$repo" apply --check "$patch"
    git -C "$repo" apply "$patch"
fi
if [[ $install_sources == yes ]]; then
    cp -R "$here/src" "$dest"
    touch "$repo/games/totk/runtime/world_survey.c"
fi
echo "Lonk installed. Rebuild the TotK app."
