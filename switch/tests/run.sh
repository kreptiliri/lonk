#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cc=(clang)
cxx=(clang++)
if [[ $(uname -s) == Darwin ]]; then
    cc=(xcrun clang)
    cxx=(xcrun clang++)
fi
flags=(-O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -Isrc)
"${cc[@]}" -std=c11 "${flags[@]}" -DLONK_SWITCH_MOCK_SVC=1 \
    tests/test_mem.c src/mem_safe.c src/lonk_config.c -o "$tmp/memory"
"$tmp/memory"
"${cc[@]}" -std=c11 "${flags[@]}" -DLONK_MEM_BOUNDS_ONLY=1 \
    tests/test_mem.c src/mem_safe.c src/lonk_config.c -o "$tmp/bounds"
"$tmp/bounds"
"${cc[@]}" -std=c11 "${flags[@]}" tests/test_pad.c src/pad_v143.c -o "$tmp/pad"
"$tmp/pad"
"${cxx[@]}" -std=c++20 "${flags[@]}" tests/test_image.cpp -o "$tmp/image"
"$tmp/image"
"${cc[@]}" -target aarch64-none-elf -c src/probe.s -o "$tmp/probe.o"
for src in mem_safe pad_v143; do
    "${cc[@]}" -std=c11 "${flags[@]}" -DLONK_SWITCH_MOCK_SVC=1 -c "src/$src.c" -o "$tmp/$src.o"
done
"${cc[@]}" -std=c11 "${flags[@]}" -DLONK_TARGET_GUEST=1 -DLONK_GUEST_ALLOW_ACTIVE=0 \
    -DTOTK_GAME_V143=1 -c ../src/lonk_guest_core.c -o "$tmp/guest.o"
"${cc[@]}" -std=c11 "${flags[@]}" -DLONK_MEM_BOUNDS_ONLY=1 -c src/mem_safe.c -o "$tmp/bounds.o"
for profile in CANARY OBSERVE_2DAB68 OBSERVE_2DABB8 OBSERVE_2DAB68_RECOMP OBSERVE_2DABB8_RECOMP; do
    objs=(tests/test_hook.cpp)
    if [[ $profile == *_RECOMP ]]; then
        objs+=(-DLONK_MEM_BOUNDS_ONLY=1 "$tmp/bounds.o")
    else
        objs+=("$tmp/mem_safe.o")
    fi
    if [[ $profile == CANARY ]]; then
        objs+=("$tmp/guest.o")
    else
        objs+=("$tmp/pad_v143.o")
    fi
    "${cxx[@]}" -std=c++20 "${flags[@]}" -Itests/stubs -DLONK_SWITCH_MOCK_SVC=1 \
        -DLONK_GUEST_ALLOW_ACTIVE=0 "-DLONK_PROFILE_${profile%_RECOMP}=1" \
        "${objs[@]}" -o "$tmp/hook"
    "$tmp/hook"
done
"${cxx[@]}" -std=c++20 "${flags[@]}" -Itests/stubs -DLONK_SWITCH_MOCK_SVC=1 \
    -DLONK_GUEST_ALLOW_ACTIVE=1 -DLONK_PROFILE_FULL_RECOMP=1 -DLONK_MEM_BOUNDS_ONLY=1 \
    -DLONK_SD_COMMANDS=1 tests/test_hook.cpp "$tmp/bounds.o" "$tmp/pad_v143.o" -o "$tmp/full"
"$tmp/full"
LONK_TEST_MISSING=1 "$tmp/full"
if [[ $(uname -sm) == "Darwin arm64" ]]; then
    # Use Mach-O directives for the host. Keep the ELF probe body unchanged.
    cat tests/test_probe.s > "$tmp/native.s"
    sed -n '/^lonk_probe:$/,/^lonk_resume:$/p' src/probe.s | sed '/^\./d' >> "$tmp/native.s"
    echo '    ret' >> "$tmp/native.s"
    "${cc[@]}" "$tmp/native.s" -o "$tmp/native"
    "$tmp/native"
    echo "PASS native arm64 probe stack, LR, GPR, SIMD, NZCV, FPCR and FPSR"
fi
for bad in "-DLONK_PROFILE_OBSERVE_2DAB68 -DLONK_SD_COMMANDS=1" \
           "-DLONK_PROFILE_CANARY -DLONK_PROFILE_OBSERVE_2DAB68" \
           "-DLONK_PROFILE_CANARY -DLONK_MEM_BOUNDS_ONLY=1" \
           "-DLONK_PROFILE_OBSERVE_2DAB68 -DLONK_GUEST_ALLOW_ACTIVE=1"; do
    read -r -a defs <<< "$bad"
    if "${cxx[@]}" -std=c++20 -Itests/stubs -Isrc -fsyntax-only "${defs[@]}" \
            src/hook_v143.cpp 2>"$tmp/refusal"; then
        echo "accepted invalid probe flags: $bad" >&2
        exit 1
    fi
    grep -Eq 'LONK_SD_COMMANDS is restricted to full-recomp|Select exactly one verified Lonk profile|canary has no bounds-only observer|Switch probes must use the observe-only core' "$tmp/refusal"
done
echo "PASS compile-time rejection of mixed profiles and active gameplay"
python3 -B tests/test_module.py
