#!/bin/zsh
# Start an installed Lonk build. Keep the input file for the whole session.
set -euo pipefail

usage() {
  cat <<'EOF'
Usage: tools/play.sh --profile DIR [options]
  --profile DIR         Required. Use an existing copy of your save profile.
  --allow-real-profile  Explicitly permit the default MacNativeGames profile.
  --app PATH            App bundle (defaults to $TOTK_APP or
                        /Applications/Tears of the Kingdom.app)
  --mod DIR             RomFS overlay containing manifest.tsv
  --plugin PATH         Hot-reload library (lonk.dylib)
  --fps N               Positive integer frame rate (default 60)
  --obs                 Start Observatory recording
  --no-panel            Skip building and opening the control panel
  --dry-run             Show the launch commands without starting anything
  -h, --help            Show this help

After loading your save, paste the printed printf command into a terminal.
EOF
}

die() { print -ru2 -- "play: $*"; exit 2; }

app=${TOTK_APP:-/Applications/Tears of the Kingdom.app}
profile='' mod='' plugin='' fps=60
allow_real=0 obs=0 panel=1 dry=0
while (( $# )); do
  case "$1" in
    --app|--profile|--mod|--plugin|--fps)
      [[ -n ${2:-} && $2 != --* ]] || die "$1 needs a value"
      case "$1" in
        --app) app=$2 ;;
        --profile) profile=$2 ;;
        --mod) mod=$2 ;;
        --plugin) plugin=$2 ;;
        --fps) fps=$2 ;;
      esac
      shift ;;
    --allow-real-profile) allow_real=1 ;;
    --obs) obs=1 ;;
    --no-panel) panel=0 ;;
    --dry-run) dry=1 ;;
    -h|--help) usage; exit 0 ;;
    *) die "unknown option $1 (try --help)" ;;
  esac
  shift
done

[[ -n $profile ]] || die "--profile is required. Specify a copied profile."
# Resolve symlinks before checking, including aliases on case-insensitive disks.
profile=${profile:P}
default_profile="$HOME/Library/Application Support/MacNativeGames/TOTK/profile"
if (( ! allow_real )) && [[ ${profile:l} == */library/application\ support/macnativegames/totk/profile ||
                            $profile -ef $default_profile ]]; then
  die "refusing the default profile. Use a copy or pass --allow-real-profile."
fi
[[ -d $profile ]] || die "profile directory not found: $profile"
[[ -d $app ]] || die "app bundle not found: $app (set --app or TOTK_APP)"
[[ $fps != *[!0-9]* && $fps == *[1-9]* ]] || die "--fps needs a positive integer"
if [[ -n $mod ]]; then
  [[ -f $mod/manifest.tsv && -r $mod/manifest.tsv ]] || die "missing or unreadable $mod/manifest.tsv"
fi
if [[ -n $plugin ]]; then
  [[ -f $plugin && -r $plugin ]] || die "plugin not found or unreadable: $plugin"
fi

# A failed launch or dry run should leave no stale command file behind.
input=$(mktemp -t lonk-input)
staging=''
cleanup() {
  if [[ -n $staging ]]; then rm -f -- "$staging"; fi
  if [[ -n $input ]]; then rm -f -- "$input"; fi
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

if (( panel )); then
  source_file="${0:A:h}/lonk_panel.swift"
  cache="$HOME/Library/Caches/Lonk"
  binary="$cache/lonk_panel"
  if [[ ! -x $binary || $source_file -nt $binary ]]; then
    # Publish a complete binary even if two launches compile concurrently.
    if (( dry )); then
      print -r -- "Would build ${(q+)binary} from ${(q+)source_file}"
    else
      mkdir -p -- "$cache"
      staging=$(mktemp "$cache/panel.XXXXXXXX")
      xcrun swiftc -O "$source_file" -o "$staging"
      mv -f -- "$staging" "$binary"
      staging=''
    fi
  fi
fi

launch=(open -n -a "${app:P}"
        --env TOTK_SURVEY=1 --env TOTK_SLOT_OWNER=lonk
        --env "TOTK_PROFILE_DIR=$profile" --env "TOTK_INPUT_FILE=$input"
        --env "TOTK_UNCAPPED_HZ=$fps")
if [[ -n $mod ]]; then launch+=(--env "TOTK_ROMFS_MODS=${mod:P}"); fi
if [[ -n $plugin ]]; then launch+=(--env "TOTK_LONK_PLUGIN=${plugin:P}"); fi
if (( obs )); then launch+=(--env TOTK_LONK_OBS=1); fi

if (( dry )); then
  print -r -- "${(q+)launch[@]}"
  if (( panel )); then print -r -- "${(q+)binary} ${(q+)input} &"; fi
else
  "${launch[@]}"
  if (( panel )); then
    "$binary" "$input" &
  fi
fi

print -r -- "After loading your save, run:"
print -r -- "printf '%s\\n' 'survey lonk twin' 'survey lonk start' 'survey lonk buddy' >> ${(q+)input}"
# The runtime reads this file continuously. Append commands without replacing it.
if (( ! dry )); then input=''; fi
