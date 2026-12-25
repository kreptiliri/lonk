# Lonk

Lonk is an AI second Link for *Tears of the Kingdom*. He sprints, climbs, swims, and shield-surfs
beside you, hops onto the back of your horse, fights packs with swords, spears, and bows, drops you
a hot seared steak when you're down to your last hearts, and photobombs your selfies. Swing at him
twice and he puts on the Yiga set and hunts you down.

![Riding double across Hyrule Field with Lonk](docs/images/horse.jpg)

<table>
  <tr>
    <td width="50%" align="center">
      <img src="docs/images/combat.jpg" alt="Flanking a Silver Bokoblin together" width="100%" /><br />
      <sub>Co-op combat</sub>
    </td>
    <td width="50%" align="center">
      <img src="docs/images/surf.jpg" alt="Shield surfing downhill side by side" width="100%" /><br />
      <sub>Synced shield surfing</sub>
    </td>
  </tr>
</table>

> Play on **Windows/Linux PCs** with `totk-pc-recomp` or **Apple silicon Macs** with
> [MacNativeGames](https://github.com/ly05010419/MacNativeGames). Full gameplay and the floating
> HUD were verified live on native Windows (`totk-pc-recomp v0.5.4`) and macOS. Linux, modded
> Switch hardware, and emulators remain unverified.
> [Download v3.1](https://github.com/kreptiliri/lonk/releases/latest) · [Get started](#trying-it) · [How he works](docs/how-it-works.md)

## What he actually does

- **Your twin, without breaking your `+` menu.** Cloned into his own actor (`zzLonkActor`) so the
  inventory Link stays stock. Mirrors your armor, dyes, weapons, bows, shields, and physical fuses,
  or wears any of 24 outfits of his own while still matching your gear.
- **Goes everywhere you go.** Runs, sprints, climbs cliffs, swims, glides in formation, ducks through
  low passages, matches sky low-gravity jumps, and [shield-surfs](docs/how-it-works.md#shield-surfing)
  downhill with mid-air flip entries. Hop on a horse and he climbs right behind your saddle
  (`survey lonk pillion off` sends him back on foot).
- **Fights like he means it.** Wields 1H swords, 2H heavy weapons, spears (`lonkmod63`), and an
  independent 6-arrow pool with weapon trails, sparks, and `SLink2` audio (including a pitched 1.36×
  parry chime). Reads real enemy swings and arrows to block, dodge, parry, and guard-break.
- **Plays *off* you in co-op.** Draw your bow and he peels rushers off you; ZL-lock a boss and he
  flanks behind it; charge a 2H spin or throw a Bomb Flower and he gives you room while covering with
  arrows.
- **Battlefield Medic.** Drop to four hearts or less and he breaks off combat to bring you one of
  eight roasted meals on flat, dry ground, saving the best feasts for emergencies.
- **Rivalries, duels & personality.** Hold ZL in a duel to lock on, block, and parry (lethal on
  Auto; use `survey lonk ff off` to spar). Provoke him twice in 4 s for **Nemesis**, or whistle to
  call truce. Outside combat he whistles back, blocks friendly pokes with an unimpressed stare,
  chills by campfires, celebrates final blows, and cycles three poses for your camera.

Turn **Brain** on and he improvises, sticking with you on the road and messing around when you stop.

| Mood | What he does |
|---|---|
| `buddy` | sticks beside you, fights nearby monsters (18 m scan / 24 m leash), rejoins after |
| `fight` | hunts monsters farther afield (32 m scan / 54 m leash) and keeps looking after kills |
| `stay` | holds position and watches you |
| `stalk` / `behind` / `block` | follows closely, sneaks behind your back, or cuts ahead to block you |
| `gift` / `wander` / `hide` / `race` | brings weather gifts, explores & snacks, plays hide-and-seek, or races 44 m |
| `photo` / `party` / `mad` / `flee` | poses for selfies (3 poses), celebrates, pranks you, or bolts |
| `spar` / `duel` / `nemesis` | joins your fight, 1v1s you (whistle to end), or stalks and hunts you |

Whistle once to call him (or end a duel/hunt); whistle twice within 5 s to make him stay. He also
reacts to Ultrahand, Recall, Ascend, chests, cooking, scope, weather, campfires, and big drops.

## Coming next

A visible paraglider canopy of his own and a deck perch on larger Zonai builds.

## What's in this repo

Runtime C sources, the integration patch, mod builder, and tools. Zero game assets included.

- [src/](src/): the C runtime ([Runtime layout](#runtime-layout)).
- `patches/lonk.patch` & `patches/BASE_COMMIT`: ordered includes in `world_survey.c` and v1.4.3 addresses in `game_version.h`.
- `apply.sh`: applies the patch and installs `src/` into `games/totk/runtime/lonk/`.
- [mod/make_mod.py](mod/make_mod.py): builds the [8-file RomFS overlay](docs/how-it-works.md#picking-a-body) (`zzLonkActor`, 433-node ASB with spears & horse pillion, ELink2/SLink2 cues, and RESTBL headroom).
- [tools/play.sh](tools/play.sh) & [tools/preflight.sh](tools/preflight.sh): one-command profile-safe launcher and release gate.
- `tools/plugin.sh` & [tools/lonk_panel.swift](tools/lonk_panel.swift): hot-reload `.dylib` builder and floating macOS HUD.
- `tools/observatory/`: zero-dependency Python 3 session readers (`lens.py`).
- [docs/how-it-works.md](docs/how-it-works.md): engineering notes, addresses, and measurements.

## Trying it

Use your own **TOTK 1.4.3 dump** and a **copy of your whole save profile**. Quit the game
before copying and keep the test profile separate from the original.

### Windows (`totk-pc-recomp`) + Floating HUD

1. Download **`Lonk-v3.1-Windows-totk-pc-recomp.zip`** from the
   [latest release](https://github.com/kreptiliri/lonk/releases/latest) and unzip it. It includes
   the prebuilt CI-verified `full-recomp` plugin (`mods/Lonk/exefs/`), `LonkPanel.exe`,
   `Launch Lonk.bat`, and the standalone RomFS builder (`mod-builder/`).
2. Generate the eight RomFS files locally from your own extracted v1.4.3 RomFS (zero game assets
   are distributed; needs Python 3 and `zstandard`):

   ```bat
   python -m pip install zstandard==0.25.0
   python mod-builder\make_mod.py --standalone "C:\path\to\extracted-v143-romfs" "mods\Lonk\romfs"
   ```

3. Copy `mods\Lonk\`, `LonkPanel.exe`, and `Launch Lonk.bat` into your `totk-pc-recomp` game
   folder (next to `totk.exe`, using a copied save profile). Re-run the `totk-pc-recomp`
   installer once on that folder to lift the Lonk plugin, then double-click **`Launch Lonk.bat`**.
   **Alt+L** shows or hides the floating panel.

The HUD appends commands to `<game>\profile\sdcard\lonk\commands.txt` and reads live status
from `<game>\logs\totk.log`. You can also switch modes with **L+R+D-pad** or **Q+R+1/2/3/4**.
Linux uses the same `mods/Lonk/` ExeFS + RomFS layout without `LonkPanel.exe`.

<details>
<summary>Building the ExeFS plugin and Windows HUD from source</summary>

1. Build the eight RomFS files from the repo root:

   ```sh
   python3 -m pip install zstandard==0.25.0
   python3 mod/make_mod.py --standalone <extracted-v143-romfs> <mod-dir>/romfs
   ```

2. Build [`full-recomp`](switch/README.md#build-and-test), place its `subsdk9` and `main.npdm` in
   `<game>/mods/Lonk/exefs/`, and re-run the `totk-pc-recomp` installer whenever you replace the
   module.
3. On Windows, run [`tools\build_win_panel.bat`](tools/build_win_panel.bat) to compile
   [the HUD](tools/lonk_panel_win.cs) with the built-in .NET Framework `csc.exe` (zero third-party
   dependencies) and copy `tools\LonkPanel.exe` beside `totk.exe`.

</details>

### Apple silicon Macs

Start in the Lonk checkout with a source build of [MacNativeGames](https://github.com/ly05010419/MacNativeGames).
Use one Terminal tab with absolute paths.

### 1. Build once

Follow the [MacNativeGames build prerequisites](https://github.com/ly05010419/MacNativeGames/tree/43f53b4307969208317def5b533ec4d44221ca68#build-the-app),
then build the patched app into a separate work folder:

```sh
port="/path/to/MacNativeGames"
work="/path/to/TOTK_build"
app="/path/to/Lonk Test.app"
profile="/path/to/profile-copy"

git -C "$port" checkout --detach "$(cat patches/BASE_COMMIT)" &&
./apply.sh "$port" &&
python3.14 "$port/build_app.py" "/path/to/base.xci" -k "/path/to/prod.keys" \
  --update "/path/to/1.4.3.nsp" --work "$work" -o "$app"
```

Build the 8-file RomFS overlay from your extracted 1.4.3 RomFS with [asb](https://github.com/dt-12345/asb)
(keep the output and extracted files private):

```sh
tree="$work/totk"
test -d "$tree/build/v143" && test -d "$tree/extracted/v143/romfs" &&
scratch=$(mktemp -d "$tree/lonk.XXXXXXXX") &&
git clone https://github.com/dt-12345/asb.git "$scratch/asb" &&
git -C "$scratch/asb" checkout --detach cdb25f3c8678f25ade73769d83be507e4432b0bf &&
python3 -m venv "$scratch/venv" &&
"$scratch/venv/bin/python" -m pip install zstandard==0.25.0 mmh3==5.3.1 &&
"$scratch/venv/bin/python" mod/make_mod.py "$port" "$tree/extracted/v143/romfs" \
  "$scratch/asb" "$scratch/mod" &&
printf 'scratch=%s\n' "$scratch"
```

### 2. Play

Launch the game (60 fps) and floating HUD together with [play.sh](tools/play.sh):

```sh
./tools/play.sh --app "$app" --profile "$profile" --mod "$scratch/mod"
```

Load your save, click **Spawn twin**, then **Buddy** (or **Fight**). Friendly fire starts on **Auto**;
click **Off** before practicing a duel. Add `--obs` to record, `--no-panel` to skip the HUD,
`--plugin "$scratch/lonk.dylib"` for hot reload, or `--dry-run` to preview the command.

<details>
<summary>Starting manually without play.sh</summary>

Make an empty commands file before launch and append to it (never replace it). `TOTK_SLOT_OWNER`
accepts lowercase `a–z`, digits, `-` and `_` (the survey refuses `user`).

```sh
test -d "$app" && test -d "$profile" && test -s "$scratch/mod/manifest.tsv" &&
TOTK_INPUT_FILE=$(mktemp -t lonk-input) &&
export TOTK_INPUT_FILE &&
open -n -a "$app" \
  --env "TOTK_SURVEY=1" --env "TOTK_SLOT_OWNER=lonk" \
  --env "TOTK_PROFILE_DIR=$profile" --env "TOTK_ROMFS_MODS=$scratch/mod" \
  --env "TOTK_INPUT_FILE=$TOTK_INPUT_FILE"
```

Once loaded in the world:

```sh
printf '%s\n' 'survey lonk ff off' 'survey lonk twin' 'survey lonk start buddy' >> "$TOTK_INPUT_FILE"
```

Optional standalone HUD build:

```sh
xcrun swiftc -O tools/lonk_panel.swift -o "$scratch/lonk_panel" &&
"$scratch/lonk_panel" "$TOTK_INPUT_FILE" &
```

</details>

### Floating HUD

The translucent macOS panel floats over full-screen play without stealing keyboard input. Release the
camera with backtick (`` ` ``) to click or drag; **⌥L** toggles visibility (**Mini** collapses to a
compact strip; click **⌨ ⌥L** to focus **S** for Style & more or **Esc** to fold).

- **Modes & duels:** `Spawn twin`, `Call Buddy`, `Buddy`, `Fight`, `Brain`, `Guard`, `Duel · 1v1`,
  `Nemesis`, Friendly Fire (`Auto` / `On` / `Off`), `Stop`, and `Save 15s`.
- **Enemies:** `Random Foe` (terrain-snapped 10 m ahead), `Wave ×3` (3 distinct ground skirmishers),
  and `Spawn ▾` (20 verified v143 enemies across **Skirmish**, **Flying**, and **Bosses & Heavy**).
- **Style & more:** Quick outfits (`Twins`, `Yiga`, `Wild`, `Random`, 24 armor sets), emotes, extra
  moods, Surf test, Elemental VFX, `Obs` (`Lite`/`On`/`Off`), and status checks.
- **Live strip:** Shows active mode, FF, SFX, Obs state, and log freshness (**Live** / **Stale** / **Offline**).

### Commands

Append one command per line to `TOTK_INPUT_FILE`. Timers count 60ths of a second.

| Command | What it does |
|---|---|
| `survey lonk start [mood]` / `<mood> <frames>` | spawn or switch mood (omit mood to enable Brain) |
| `survey lonk fight` / `duel` / `nemesis [on\|off\|status]` | PvE hunt, 1v1 duel (whistle to end), or Nemesis stalk |
| `survey lonk ff auto\|on\|off\|status` | friendly fire mode (Auto = lethal in duels) |
| `survey lonk pillion on\|off` | toggle horseback pillion riding (on by default) |
| `survey lonk twin` / `naked` / `outfit <set\|random>` | mirror all gear, strip, or wear one of 24 armor sets |
| `survey lonk sfx on\|off\|status` / `vfx [elemental on\|off]` | audio cues, VFX status, and opt-in dragon elemental effects |
| `survey lonk emote <name>` / `sheathe` / `hit [gift\|eat\|silly]` | emotes (`look`, `eat`, `yuck`, `jump`, `sulk`, `surprise`), sheathe, or prank |
| `survey lonk nobuddy\|buddyok` / `nostalk\|stalkok` / `stop` | toggle autonomous picks or stop |
| `survey lonk mark [note]` / `obs [on\|lite\|off]` / `simrec [on\|off]` | save 15 s mark, toggle session recording (use `lite` for long runs), or record replay frames |
| `survey lonk surf run\|off\|pose <3056..3069>\|status` | test shield surfing or preview clips |
| `survey lonk pose <name>` / `goto <r> <f> [m/s]` / `spawn prop <Name>` | preview animation loops, move relative to you, or spawn props |

Armor sets: `hylian`, `wild`, `zora`, `desert`, `snowquill`, `flamebreaker`, `stealth`, `climbing`,
`radiant`, `soldier`, `rubber`, `barbarian`, `royal`, `glide`, `froggy`, `miner`, `ember`, `charged`,
`frostbite`, `mystic`, `zonaite`, `awakening`, `depths`, `yiga`.

Session recordings (`lonk_session_<time>.obs`, off by default) capture both Links' 127 bones, gear,
inputs, nearby actors, and ground scans. Keep them private; inspect them with [lens.py](tools/observatory/lens.py)
(`odd`, `find in rock`, `compare feet`).

### Hot reload & preflight

Rebuild the plugin without restarting the game (state carries over via [`KEEP_REG`](docs/how-it-works.md#how-the-runtime-builds);
RomFS mod edits still need a restart):

```sh
./tools/plugin.sh "$port" "$tree" "$scratch/lonk.dylib"
```

Run [preflight.sh](tools/preflight.sh) before publishing (checks diff, privacy, shell/Python syntax,
Swift panel, reverse glue patch, and strict plugin build):

```sh
./tools/preflight.sh --macnative "$port" --build "$tree"
```

## Known limits

- **Flurry Rush** doesn't trigger on Lonk's attacks (duels use missed-swing counter openings instead).
- **Weapons:** draws/sheathes animate standing still (instant while moving); 2H weapons rest one-handed.
- **Navigation:** thin fences, tight trees, and sharp shrine corners can still snag him; powered shield
  fuses fall back to bare shields for safety.

## Runtime layout

Both the app and plugin compile `world_survey.c` as one unity translation unit in the order below
(preserving static visibility and `KEEP` state). Compile only `world_survey.c`; touch it before
incremental app builds so Make picks up module edits.

| Module | What to look for |
| --- | --- |
| [state.c](src/state.c) | Shared state, `KEEP_REG`, initialization, spawning, and trails |
| [physics.c](src/physics.c) | Engine calls, raycasts, and actor queries |
| [body.c](src/body.c) | Bones, foot IK, saddle math, pose diagnostics, and input probes |
| [animation.c](src/animation.c) | Dive paths, inspection commands, animation slots, and moods |
| [gear.c](src/gear.c) | Placement, dressing, weapon links, and draw state |
| [combat.c](src/combat.c) | Arrows, enemy tracking, PvE defense, co-op choreography, melee, VFX, and SFX |
| [step.c](src/step.c) | Phased per-frame loop, reactions, fighting, pillion riding, and traversal |
| [recorder.c](src/recorder.c) | Frame/sim capture, marks, and alarms |
| [survey.c](src/survey.c) | Commands, pause checks, duel camera, tick dispatch, and rwlock plugin reload |

Re-running `./apply.sh /path/to/MacNativeGames` accepts identical sources. For development with
sibling checkouts, symlink `games/totk/runtime/lonk` to `../../../../lonk/src` and publish edits
directly in `src/`. Regenerate `patches/lonk.patch` only when `world_survey.c` or `game_version.h` changes:

```sh
git -C ../MacNativeGames diff "$(cat patches/BASE_COMMIT)" -- \
  games/totk/runtime/game_version.h games/totk/runtime/world_survey.c > patches/lonk.patch
git -C ../MacNativeGames apply --check --reverse ../lonk/patches/lonk.patch
git diff --check
```

## ExeFS profiles and packaging

The [profile guide](switch/README.md) covers all seven modules, including the no-hook canary
and read-only observers for testing new hosts. The [offline patcher](tools/lonk_patcher.py)
checks the module pair against its build manifest and can build the RomFS overlay in one install.

## License

MIT, see [LICENSE](LICENSE). The patch modifies MacNativeGames, which is also MIT
(Copyright (c) 2026 MacNativeGames contributors), see [NOTICE](NOTICE). Any Switch binary linked
against upstream `exlaunch` is covered by GPLv2, see [switch/LICENSE-EXLAUNCH.md](switch/LICENSE-EXLAUNCH.md)
(the C core in [src/](src/) remains MIT).
