#!/bin/zsh
# Offline release checks. All compiler output stays outside the checkout.
set -euo pipefail

usage() {
  cat <<'EOF'
Usage: tools/preflight.sh [--macnative CHECKOUT [--build TREE]]
  --macnative CHECKOUT  Check that the installed glue patch reverses cleanly
  --build TREE          Also build a temporary plugin against the TotK tree
                        containing build/v143 (requires --macnative)
  -h, --help            Show this help
EOF
}

die() { print -ru2 -- "preflight: $*"; exit 2; }
port='' tree=''
while (( $# )); do
  case "$1" in
    --macnative|--build)
      [[ -n ${2:-} && $2 != --* ]] || die "$1 needs a directory"
      [[ -d $2 ]] || die "directory not found: $2"
      if [[ $1 == --macnative ]]; then port=${2:P}; else tree=${2:P}; fi
      shift ;;
    -h|--help) usage; exit 0 ;;
    *) die "unknown option $1 (try --help)" ;;
  esac
  shift
done
[[ -z $tree || -n $port ]] || die "--build requires --macnative"
# In a subdirectory git apply can skip every file outside that directory.
if [[ -n $port && $(git -C "$port" rev-parse --show-toplevel) != "$port" ]]; then
  die "--macnative needs the checkout root"
fi

cd -- "${0:A:h:h}"
[[ $(git rev-parse --show-toplevel) == "$PWD" ]] || die "expected a Lonk Git checkout"
scratch=$(mktemp -d -t lonk-preflight)
trap 'rm -rf -- "$scratch"' EXIT
trap 'exit 1' HUP INT TERM

passed=0
check() {
  local label=$1
  shift
  if ! "$@"; then
    print -ru2 -- "FAIL  $label ($passed checks passed)"
    exit 1
  fi
  (( ++passed ))
  print -r -- "PASS  $label"
}

shell_syntax() {
  local script
  for script in apply.sh tools/*.sh; do
    zsh -n "$script" || return 1
    bash -n "$script" || return 1
  done
}

privacy() {
  # Report filenames only. A grep error must never count as a clean scan.
  local paths='/(Users|home|Volumes|private|tmp|root|var/folders|mnt)/|[A-Z]:\\Users\\'
  local email='[[:alnum:]_.%+-]+@[[:alnum:].-]+\.[[:alpha:]]{2,}'
  local secrets='-----BEGIN ([A-Z0-9]+ )?PRIVATE KEY-----|/\.ssh/|/(Desktop|Downloads|Documents)/'
  if LC_ALL=C git grep -ailE "$@" -e "$paths" -e "$email" -e "$secrets" --; then
    return 1
  else
    [[ $? == 1 ]]
  fi
}

check 'working tree whitespace' git diff --check
check 'staged whitespace' git diff --cached --check
check 'shell syntax' shell_syntax
check 'tracked file privacy' privacy
check 'staged file privacy' privacy --cached
check 'Python syntax' env PYTHONPYCACHEPREFIX="$scratch/pycache" python3 -m py_compile \
  mod/make_mod.py tools/observatory/*.py
check 'Swift panel' xcrun swiftc -O tools/lonk_panel.swift -o "$scratch/lonk_panel"
if [[ -n $port ]]; then
  check 'installed glue patch' git -C "$port" apply --check --reverse "$PWD/patches/lonk.patch"
  if [[ -n $tree ]]; then
    check 'strict plugin build' tools/plugin.sh "$port" "$tree" "$scratch/lonk.dylib"
  fi
fi
print -r -- "Preflight passed ($passed checks)"
