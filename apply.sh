#!/bin/bash
# Apply the upstream glue and install a self-contained copy of Lonk.
set -eu
if [[ $# != 1 || -z ${1:-} ]]; then
    echo "usage: ./apply.sh /path/to/MacNativeGames" >&2
    exit 2
fi
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
repo=$(CDPATH= cd -- "$1" && pwd -P)
runtime="$repo/games/totk/runtime"
if [[ ! -d $runtime || $(git -C "$repo" rev-parse --show-toplevel) != "$repo" ]]; then
    echo "Expected a MacNativeGames checkout root at $repo" >&2
    exit 1
fi
base=$(cat "$here/patches/BASE_COMMIT")
head=$(git -C "$repo" rev-parse --verify HEAD)
if [[ $head != "$base" ]]; then
    echo "Warning: expected MacNativeGames $base, found $head. Checking patch compatibility only." >&2
fi

patch="$here/patches/lonk.patch"
dest="$runtime/lonk"
stage=
if [[ -e $dest || -L $dest ]]; then
    if [[ $dest -ef "$here/src" ]] || { [[ -d $dest && ! -L $dest ]] && diff -qr "$here/src" "$dest" >/dev/null; }; then
        echo "Lonk sources already installed."
    else
        echo "Refusing to overwrite $dest. Review and move it aside before retrying." >&2
        exit 1
    fi
else
    # Stage on the destination filesystem so installation is a single rename.
    stage=$(mktemp -d "$runtime/.lonk.XXXXXXXX")
    trap 'rm -rf "$stage"' EXIT
    cp -R "$here/src" "$stage/lonk"
    diff -qr "$here/src" "$stage/lonk"
fi

apply_patch=yes
if git -C "$repo" apply --check --reverse "$patch" 2>/dev/null; then
    echo "Lonk patch already applied."
    apply_patch=no
else
    git -C "$repo" apply --check "$patch"
fi
if [[ -n $stage ]]; then
    mv "$stage/lonk" "$dest"
fi
if [[ $apply_patch == yes ]]; then
    if ! git -C "$repo" apply "$patch"; then
        if [[ -n $stage ]]; then
            mv "$dest" "$stage/lonk"
        fi
        exit 1
    fi
elif [[ -n $stage ]]; then
    touch "$runtime/world_survey.c"
fi
echo "Lonk installed. Rebuild the TotK app."
