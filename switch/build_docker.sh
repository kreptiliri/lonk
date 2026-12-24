#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
# Refresh only after testing both pins. Use the manifest-list digest for both CPU architectures.
image=devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282
revision=f9f4b0dd07b68f97958cb9c79228bbca22ca80d5
profile=${LONK_PROFILE:-observe}
case "$profile" in
    canary|observe|observe-2dabb8|observe-recomp|observe-2dabb8-recomp|follow-recomp|full-recomp) ;;
    *) echo "Unsupported LONK_PROFILE" >&2; exit 2 ;;
esac
command -v docker >/dev/null || { echo "Docker is required for this build" >&2; exit 1; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
git init -q "$tmp/exlaunch"
git -C "$tmp/exlaunch" fetch -q --depth 1 https://github.com/shadowninja108/exlaunch.git "$revision"
git -C "$tmp/exlaunch" checkout -q --detach FETCH_HEAD
test "$(git -C "$tmp/exlaunch" rev-parse HEAD)" = "$revision"
# The Makefile applies patches/sdk20.patch to a disposable staged copy.
test -s patches/sdk20.patch
mkdir -p out/exefs build.work
if [[ ${LONK_SOURCE_BUNDLE:-0} == 1 ]]; then
    git -C "$tmp/exlaunch" archive --prefix=exlaunch/ --format=tar.gz HEAD > out/exlaunch.tar.gz
    cp "$tmp/exlaunch/LICENSE" out/COPYING
    cp LICENSE-EXLAUNCH.md out/
fi
docker run --rm --network=none \
    -v "$tmp/exlaunch:/exlaunch:ro" -v "$PWD/../src:/work/src:ro" \
    -v "$PWD:/work/switch:ro" -v "$PWD/out/exefs:/work/switch/out/exefs" \
    --tmpfs /work/switch/build.work:exec -w /work/switch "$image" \
    make -j2 EXLAUNCH_DIR=/exlaunch LONK_PROFILE="$profile"
python3 tests/verify_module.py --profile "$profile" --check-manifest out/exefs
