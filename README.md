# Lonk

A second Link for *Tears of the Kingdom*. He follows you around, copies your jumps, hides from you and brings
you a pepper when you're cold. Dress him like you and go find a Bokoblin. He'll fight beside you. Come out
of it with a heart left and he might bring you dinner. Swing at him twice and you might have another fight.

[Trying it](#trying-it) takes an Apple silicon Mac, a source build of [MacNativeGames](https://github.com/ly05010419/MacNativeGames),
your own dump of 1.4.3 and a copy of your profile. It's single player. The [floating HUD](#floating-hud) is optional.

## Where he's at

- **He has a body, Link's own.** Link himself can't be spawned twice, so I made a copy of the inventory
  Link. He looked invisible outside the menu, but it turned out he was just teleporting himself to the
  middle of the map every frame. Pinned next to you, he's there. Open `+` and the original still tries
  on your weapons the way he always did.
- **He gets dressed.** As your twin he waits out of sight while his clothes go on. He watches your armor,
  dyes, weapons and fused parts. Give him an outfit of his own and he still copies your weapons.
- **He runs and sprints** with Link's own strides. He finds the ground with physics rays, so sky islands,
  caves and bridges count. I bend his knees to put his feet on slopes. Uphill he uses Link's longer steps.
- **He climbs and swims.** He catches the wall in a hang, fits his hands and feet to it and checks there's
  room to pull himself up. In deep water he swims with a push on each stroke and treads water when you stop.
- **He shield surfs.** Equip a shield, let him copy it in Buddy and [take him downhill](docs/how-it-works.md#shield-surfing).
  He rolls onto it in the air, carves along beside you and coasts as he puts it away.
- **He glides** off a ledge beside you, banking into turns. He hasn't got a paraglider of his own yet.
  On horseback or at the controls of a vehicle, look behind you. He tries to follow on foot over dry ground.
  If the route runs out he waits for you to get off.
- **He sees.** A ring of rays tells him what's nearby. He also reads what you're doing from your animation
  commands. If you die he comes back a couple of seconds after you do.
- **He can hurt things.** His sword has its own attack body. I turn it on for the part of the swing that
  hits. Corner him with two monsters and he can spin through both. He dodges out of a tight spot,
  comes straight back swinging and draws his bow for flyers. A monster can hurt him too. He can
  block a blow or an arrow, parry a swing and hop out of the way of a heavy one.
- **He can hurt you too.** Hold ZL in a duel and you can lock onto him, block and parry. His cuts and arrows
  can kill you. I use `survey lonk ff off` for practice.

His sword leaves a white trail, a charged spin draws a full circle and a heavy slam kicks up a ring of
sparks and dust. The sparks can't hurt anything. The game supplies the swing, bow and voice sounds through SLink2.

With his brain on he picks something to do every few seconds. He tends to stick with you on the move
and play when you stand still.

| Mood | What he does |
|---|---|
| stalk | walks up and stares at you from a step away |
| buddy | keeps pace beside you, fights nearby enemies and comes back when he's done |
| stay | waits where he is and watches you |
| block | overtakes round your side, then stands in your way |
| gift | brings you something, celebrates and bolts. A pepper if you're freezing, a hydromelon if you're too hot |
| behind | turns up right behind you and startles if you turn round |
| wander | picks somewhere he can walk to, goes there and looks around or has a snack |
| hide | finds a spot you can't see. Find him and he runs |
| race | races you up to 44 m along a clear stretch. From the panel he waits for you to set off |
| fight | hunts monsters farther afield, follows you between sightings and keeps looking after a kill |
| spar | joins in against an enemy he's seen you fighting |
| flee | takes the clearest way away from you |
| party | celebrates |
| mad | steps back and gets his own back with a prank |
| photo | gets in your shot, over your shoulder for a selfie |
| duel | circles, guards, dodges and attacks you. Hold ZL to target him. Whistle to end it |

Pick **Buddy** and he stays close. Pick **Fight** for [PvE](docs/how-it-works.md#fighting-beside-you-and-medic)
and he looks for monsters out to 32 m and can chase them up to 54 m from you. In **Duel** you're
his opponent. In **Nemesis** he hides and hunts you.

Take a hit that leaves you alive on four hearts or less and he can break off a fight to bring you
one of eight roasted meals. That's **Medic**. He saves the best ones for when you're down to a heart
and a half. He needs a flat, dry spot near your feet. Pick it up and eat it yourself. He won't do
it during a rivalry or with friendly fire active.

While he's following you he watches you too.

- Target an enemy and he turns to face it. He can join in, circle round a big enemy or try a clear bow
  shot at a flying one. If something closes in on you he can switch targets. Sneak and he holds back.
- He copies your side hops, flips, sword cuts, spear thrusts and bow shots, even in the air. He fires
  real arrows you can pick up. He has six of his own to reuse, copies only two physical fuses and
  leaves your pouch alone. Throw something and he'll turn to watch it go.
- He crouches and follows your footsteps through low passages. On a jump he watches how fast your rise
  slows down so he can jump with you in low gravity.
- Take out the camera and he tries to get in the shot. In a selfie he's behind your shoulder.
- Build something, use Recall or Ascend, open a chest, cook or look through the scope and you can catch
  a reaction. He notices heat, cold and big drops too. Stop beside a campfire or a cooking pot and he
  might settle down and have a snack.
- Swing at him once and you can get a prank. Swing twice in 4 s facing him within 3 m, clear of enemies,
  and he can put on the Yiga set and challenge you. **With friendly fire on Auto this can kill you.**
- Whistle and he comes running. Whistle again within 5 s and he stays till the next one. In Duel or
  Nemesis the first whistle calls it off. In Fight he comes back for 15 s, then resumes hunting.

## Where he's going

I'd like to give him a paraglider canopy of his own and a perch on larger Zonai builds. Riding
pillion behind you on a horse is now working in play, anchored to your saddle with hands-free
passenger poses and dry-ground dismounts (`survey lonk pillion off` returns to trailing on foot).

## What I built

This repo contains my runtime sources, an integration patch and tools. You supply your own dump and keys.

- [src/](src/): the C runtime. See [Runtime layout](#runtime-layout).
- `patches/lonk.patch`: the ordered includes in `world_survey.c` and address definitions in `game_version.h`.
- `patches/BASE_COMMIT`: the MacNativeGames commit the patch applies to.
- `apply.sh`: applies the patch and copies the modules into `games/totk/runtime/lonk/`.
- [mod/make_mod.py](mod/make_mod.py) builds an [eight-file RomFS overlay](docs/how-it-works.md#picking-a-body)
  from your dump. Lonk gets his own actor (`zzLonkActor`), animations and shooter. The inventory keeps
  the stock `PouchPlayer` for equip previews. The [433-node tree](docs/how-it-works.md#room-for-more-animations)
  in `lonkmod63` includes spears (`3070–3086`) and riding pillion (`3090–3101`).
  The `GuardJust` parry chime raises the pitch of the `M_Col_Static` shield clang to 1.36×.
- `tools/plugin.sh`: builds his code as a hot-reload plugin (see below).
- `tools/lonk_panel.swift`: a floating control panel (see below).
- `tools/observatory/`: the readers for the whole-session recordings (`lens.py`, python 3, nothing to install).
- [How he works](docs/how-it-works.md) is where I keep the measurements, from getting him out of the
  inventory screen to getting the game to register a parry.

## Trying it

I run him in the port's test mode on a **copy of the whole profile**. Quit the game before copying it.
Keep the copy outside the original. The game can autosave there. The survey checks one known profile path
and can't tell if any other folder you give it is your real save.

Start in the Lonk checkout. Use the same Terminal tab for all the blocks below. Change the example paths
to absolute paths on your Mac. Stop if a step fails.

### Build once

Use a fresh [MacNativeGames checkout](https://github.com/ly05010419/MacNativeGames/tree/43f53b4307969208317def5b533ec4d44221ca68#build-the-app).
Follow the port's build prerequisites first. The commands below select the commit in `patches/BASE_COMMIT`.
This example uses a base XCI and a separate 1.4.3 update.
For an NSP, use the port's shared font or firmware option too. Pick a separate work folder and app for this build.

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

The build tree contains both `build/v143` and `extracted/v143/romfs`. Build his mod there
with [asb](https://github.com/dt-12345/asb). Use a fresh output folder each time. Keep the mod and the
extracted files private. If you're updating from a build that used `PouchPlayer` for Lonk, rebuild
the overlay and restart with it.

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

### Each time you play

If you've closed that tab, set `app`, `profile` and `scratch` again using the same paths.
I use [play.sh](tools/play.sh) to launch the game and the panel together.

```sh
./tools/play.sh --app "$app" --profile "$profile" --mod "$scratch/mod"
```

That makes a fresh commands file, starts the game at 60 fps and builds the panel if it needs it.
Load your save, click **Spawn twin**, then **Buddy**. If you used `--no-panel`, keep the file
path the launcher prints and send `survey lonk twin` followed by `survey lonk start buddy`.
Friendly fire starts on **Auto**. For practice, click **Off** before starting a duel.
Add `--obs` to record, `--no-panel` to play without the HUD or `--dry-run` to see what it'll run.

### Starting by hand

Skip this if you used the launcher. Here's how I do the same setup in Terminal with friendly fire off.
`TOTK_ROMFS_MODS` points to the folder containing `manifest.tsv`. Use `lonk` for the slot owner.
The port accepts lowercase `a–z`, digits, `-` and `_`. The survey refuses `user`.

**Make an empty commands file before launching.** The app launcher clears it. The runtime opens it once
and reads from the start. Starting the runtime directly with a missing file fails, and an old file can
replay old commands. Append to the same file while playing. Don't replace it.

```sh
test -d "$app" && test -d "$profile" && test -s "$scratch/mod/manifest.tsv" &&
TOTK_INPUT_FILE=$(mktemp -t lonk-input) &&
export TOTK_INPUT_FILE &&
open -n -a "$app" \
  --env "TOTK_SURVEY=1" --env "TOTK_SLOT_OWNER=lonk" \
  --env "TOTK_PROFILE_DIR=$profile" --env "TOTK_ROMFS_MODS=$scratch/mod" \
  --env "TOTK_INPUT_FILE=$TOTK_INPUT_FILE"
```

Load your save. Once you're standing in the world, run this once in that same tab.

```sh
printf '%s\n' 'survey lonk ff off' 'survey lonk twin' 'survey lonk start buddy' >> "$TOTK_INPUT_FILE"
```

You should get one Link 4 m in front of you. Give him a moment to dress, then walk and jump. To try a duel,
append another line, hold ZL and whistle when you're done.

```sh
printf '%s\n' 'survey lonk duel' >> "$TOTK_INPUT_FILE"
```

The spawn commands turned friendly fire off. `survey lonk ff auto` puts it back to the default.
**On Auto his melee hits and arrows can kill you in a duel**, including one you started by swinging at him.

### Commands

One line per command. `start` reuses him if he's already there. Send `twin` or `nobuddy` before `start`
if you want it set from his first frame. His timers count 60ths of a second.

| Command | What it does |
|---|---|
| `survey lonk start [mood]` | spawn him or change his mood. Omit the mood and he picks for himself. Give him one and the brain stays off |
| `survey lonk <mood> <frames>` | pick any name in the [mood table](#where-hes-at), including `stay`, `party`, `mad`, `photo` and `spar`. Try `survey lonk buddy 3600` for a minute |
| `survey lonk brain <frames>` | let him choose again |
| `survey lonk fight` | keep hunting monsters until you change moods. Use `survey lonk start fight` if he isn't there yet |
| `survey lonk duel` | start a duel with him. Whistle to disengage. Give him 10 s before another |
| `survey lonk ff auto\|on\|off\|status` | Auto lets his melee hit you in a duel, On in every mood, Off in none. He only aims arrows at you in a duel with friendly fire enabled. `ff status` reports the setting |
| `survey lonk sfx on\|off\|status` | switch his extra sounds on or off, including swimming and surfing, or check playback counts. On by default |
| `survey lonk vfx` | check active effects and the current clip clock |
| `survey lonk vfx elemental on\|off` | try fire, ice or electricity on his dragon-part weapons. Off by default |
| `survey lonk nemesis [on\|off\|status]` | start him first, let him dress and get clear of enemies. Bare `nemesis` toggles the hunt. `nemesis status` reports phase, life, apples left, cooldown and friendly fire |
| `survey lonk twin` / `survey lonk naked` | copy your clothes and weapons, dyes and fuses included, or go back to his underwear |
| `survey lonk outfit <set\|random>` | keep copying your weapons with a different set of clothes. Sets are listed below |
| `survey lonk sheathe` | ask him to put his weapons away |
| `survey lonk hit [gift\|eat\|silly]` | get the prank without provoking a duel |
| `survey lonk emote <name>` | `look`, `lookup`, `eat`, `meal` (same as `eat`), `yuck`, `jump`, `sulk`, `surprise` |
| `survey lonk nobuddy` / `survey lonk buddyok` | stop or let him pick buddy himself. You can still whistle |
| `survey lonk nostalk` / `survey lonk stalkok` | the same for stalk |
| `survey lonk stop` | end the rivalry and stop the brain and follow timer |

Outfits are `hylian`, `wild`, `zora`, `desert`, `snowquill`, `flamebreaker`, `stealth`, `climbing`, `radiant`,
`soldier`, `rubber`, `barbarian`, `royal`, `glide`, `froggy`, `miner`, `ember`, `charged`, `frostbite`, `mystic`,
`zonaite`, `awakening`, `depths` and `yiga`.

He starts a duel with as much life as you have right then. Get him down to 10% or less and he can run off,
eat an apple and come back at full life. He gets two per rivalry. Fighting beside you he can keep recovering. Take him straight to zero and he sulks
and tries to leave you an apple. If you go down he lifts his chin while the scene lasts. Then he goes back
to what he was doing.

In **Nemesis** he hides, tries for a clear bow shot or comes up behind you. After two moves or 18 s he
breaks off. Stay nearby and he can come back once after 30 s. A hunt or duel lasts at most 90 s before
the result. Whistle to end either, or use `survey lonk nemesis off` to end a hunt.

### Floating HUD

I use [this little panel](tools/lonk_panel.swift) to append the same lines while I play. The launcher
opens it for you. If you started by hand, run this in the same Terminal tab from the Lonk checkout.

```sh
xcrun swiftc -O tools/lonk_panel.swift -o "$scratch/lonk_panel" &&
"$scratch/lonk_panel" "$TOTK_INPUT_FILE" &
```

The translucent panel floats over the game, even in full screen. The game keeps the keyboard. Release
the camera with the backtick key (`` ` ``) to click or drag the panel. **⌥L** hides and shows it. **Mini** folds it down
to **Expand**. If the shortcut is unavailable, the panel shows **⌨  Keys**. Use Mini and Expand.
The top right button changes from Hide to Quit. Click **⌨ ⌥L** or **⌨ Keys** to give the panel
the keyboard. Then **S** opens or closes Style & more and **Esc** folds it down.

- **Buddy** keeps him beside you. **Fight** sends him after monsters. **Brain** lets him choose and
  **Guard** tells him to stay. **Call Buddy** calls him back, spawning him if he's missing.
  **Spawn twin** sends `twin` then `start`, with his brain on.
- **Duel · 1v1** and **Nemesis** start fights with you. **Auto**, **On** and **Off** set friendly fire.
  **Stop** stops him. **Save 15s** writes the last 15 seconds of both Links.
- Under **Enemies**, **Random Foe** puts a ground skirmish enemy 10 m ahead. **Wave ×3** asks for three
  different ones in a staggered line. Ground spawns snap to the terrain so slopes don't bury them. With a
  live log the panel waits for each spawn before asking for the next. **Spawn ▾** lets you pick from 20
  enemies under **Skirmish**, **Flying** (spawned higher) and **Bosses & Heavy**.
- **Style & more** has **Twins**, **Yiga**, **Wild** and **Random**, the outfits, emotes, other moods and
  poses. **Poses & options** has **Nemesis off**, **Nemesis status**, **Friendly fire status**,
  **SFX on**, **SFX off**, **SFX status**, **VFX status**, the switches for picking Buddy and Stalk, and **Quit HUD**.
  **Surf** starts or stops a short shield ride. **Elemental VFX** switches dragon-part effects on or off.
  **Obs** starts full or **Lite** session recording or turns it off.

The strip shows his mode, friendly fire (**FF**), **SFX**, **Obs: Lite**, **Obs: On** or **Obs: Off**
and how fresh the log is. A dash means the panel hasn't seen that setting yet. Send `survey lonk obs`
to get the current one. **Live** means the log changed in the last 8 s. **Stale** or **Offline** means you
can't count on those settings being current. In Mini, hover over **Expand** for the same readout.

The first argument defaults to `TOTK_INPUT_FILE`. A second can point at a different log. Otherwise
the panel uses `TOTK_LOG_FILE` or the port's usual `totk.log`. **Sent** means it wrote the command.

### Recording a run

| Command | What I use it for |
|---|---|
| `survey lonk mark [note]` | save the last 15 s of both Links to `lonk_mark_<time>.txt` alongside the game log. Same as **Save 15s** |
| `survey lonk rec on\|off` / `survey lonk alarms on\|off` | switch the short recorder or its glitch alarms on or off |
| `survey lonk shake on\|off` | measure how hard each part of both Links jerks each frame |
| `survey lonk obs [on\|lite\|off]` | report status or choose full, lighter or no session recording. `TOTK_LONK_OBS=1` starts it at launch |
| `survey lonk simrec [on\|off]` | check or switch the extra frames for offline replay. On starts the session too. Off leaves the rest of the recording running |
| `survey lonk scan you\|him` | ask the session recorder for a scan around you or him |
| `survey lonk trace` | toggle the position log and binary trace |

The whole-session recorder is off by default. It writes both Links' 127 bones, gear, keys, mouse, camera,
nearby actors and scans of the ground to `lonk_session_<time>.obs` (about 120 MB an hour at 30 fps).
Keep it private. [lens.py](tools/observatory/lens.py) reads it back. I use `odd` to find what looked least
like Link, `find in rock` to find where he got into a wall and `compare feet` to see how he walked.

For a long run I use `survey lonk obs lite`. I still get both Links and can ask for a ground scan
when I need one. It skips the automatic scans. [Here's what I record for replay](docs/how-it-works.md#seeing-what-he-does).

### Trying a pose or a move

| Command | What it does |
|---|---|
| `survey lonk pose <name>` | play a loop for 5 s. `swim`, `fastswim` (preview), `tread`, `climb`, `cling`, `climbdown`, `climbleft`, `climbright`, `glide`, `swing`, `bowidle`, `bowwalk`, `bowair` or `off` |
| `survey lonk surf run` / `survey lonk surf off` | try a straight ride for up to 5 s or end the test. Use Buddy with a copied shield on clear ground |
| `survey lonk surf pose <3056..3069>` / `survey lonk surf status` | preview one of 14 clips or check his pose, speed and shield placement |
| `survey lonk testclimb <up m> <sideways m>` / `survey lonk testclimb off` | hold him on a wall near you or let him go. `survey lonk testjump` makes him climb-jump |
| `survey lonk swim <lift> <tread lift> <tilt> <push>` | tune his two heights, head-up angle and stroke surge |
| `survey lonk drawat\|putat <0..1>` | set when the weapon moves between his hand and his back during the clip |
| `survey lonk goto <right> <forward> [m/s]` | send him somewhere in metres from you |
| `survey equip <slot> <Name> [dye]` | equip one slot. Weapon 0, bow 7, shield 8, head 9, upper 10, lower 11. `-` copies yours |
| `survey spawn prop <Name> [forward [sideways [up]]]` | spawn a separate actor |

### Changing him without rebuilding the app

For hot reload, build the plugin before launch. Run this again after editing the installed or linked
runtime. If you reopened Terminal, set `port`, `tree` and `scratch` first.

```sh
./tools/plugin.sh "$port" "$tree" "$scratch/lonk.dylib"
```

Add `--plugin "$scratch/lonk.dylib"` to the launcher or `--env "TOTK_LONK_PLUGIN=$scratch/lonk.dylib"`
to the `open` command. The game checks for a new build every 30 game frames and on survey commands.
The host waits for calls in progress before swapping builds. His position, mood and clothes carry
over through [`KEEP_REG`](docs/how-it-works.md#how-the-runtime-builds). `survey reload` asks for a reload on the next tick.
Changes to the RomFS mod need a new mod build and a restart.

### Before a release

[preflight.sh](tools/preflight.sh) checks the diff, scans tracked and staged files for private details,
checks the shell and Python scripts and compiles the panel. I run it with both paths to check the
installed patch and build a throwaway plugin too. It doesn't launch the game.

```sh
./tools/preflight.sh --macnative "$port" --build "$tree"
```

Leave off `--build "$tree"` to skip the plugin or run `./tools/preflight.sh` in the Lonk checkout alone.

## Known issues

- **Fighting.** Flurry Rush doesn't trigger on his attacks. He can guess the wrong target in a crowd.
  I still need real fights to check the timing of his blocks and parries, boss spacing, shots at flying
  targets, switches between enemies, victory and the opening after a dodge. Heavy finishers can jerk.
  Long bow shots, ZL release at a distance, the Yiga challenge, duel rewards and Nemesis need more play.
- **Weapons.** He reaches for them standing still. Moving, they switch straight between his hands and back.
  He holds a two-hander in one hand at rest. I still want to check his stride with a spear out.
- **Getting around.** Thin fences, trees and tight turns under low ceilings can catch him. He can sink a
  foot into the ground on a hard landing. Downhill or armed he keeps his flat-ground stride. Stranded
  for a few seconds, he can pop back beside you.
- **Water, walls and air.** I've measured a wall grab and pull-up and a short test glide. The first turn
  onto a wall and the switch to landing can jerk. I still want to try the new shore transitions, updrafts,
  riding routes, shrine corners and low-gravity jumps with someone playing.
- **Clothes and fuses.** I'm still checking dye-only changes and fast swaps between weapons with the
  same name. He uses a bare shield for powered fuses. I still want to try more downhill runs with
  fused shields and check for doubled effects on dragon parts.
- **Reactions and sound.** The camp check finds the prop, so even an unlit fire can count. I still need
  to check the cues during ordinary play and listen to the mix.

## Runtime layout

Both the app and plugin compile `world_survey.c` as one translation unit. Its include order keeps static helpers visible and preserves the `KEEP` variables used for hot reload. Compile only the entry point.

| Module | What to look for |
| --- | --- |
| [state.c](src/state.c) | Shared state, initialization, spawning and trails |
| [physics.c](src/physics.c) | Engine calls, raycasts and actor queries |
| [body.c](src/body.c) | Bones, foot IK, pose diagnostics and input probes |
| [animation.c](src/animation.c) | Dive paths, inspection commands, animation slots and moods |
| [gear.c](src/gear.c) | Placement, dressing, weapon links and draw state |
| [combat.c](src/combat.c) | Arrows, enemy tracking, melee, duel contacts, effects and sound |
| [step.c](src/step.c) | Per-frame decisions, reactions, fighting and traversal |
| [recorder.c](src/recorder.c) | Frame capture, marks and alarms |
| [survey.c](src/survey.c) | Commands, pause checks, duel camera, tick dispatch and plugin reload |

Re-running `./apply.sh /path/to/MacNativeGames` accepts identical sources. If the directory differs, review and move it aside first. For development with sibling checkouts, replace the installed copy after saving any edits with a symlink from `games/totk/runtime/lonk` to `../../../../lonk/src`. Touch `games/totk/runtime/world_survey.c` before incremental app builds so Make sees module edits. The plugin script always recompiles.

Publish module edits directly in `src/`. For glue changes, run from the Lonk checkout with MacNativeGames alongside it.

```sh
git -C ../MacNativeGames diff "$(cat patches/BASE_COMMIT)" -- \
  games/totk/runtime/game_version.h games/totk/runtime/world_survey.c > patches/lonk.patch
git -C ../MacNativeGames apply --check --reverse ../lonk/patches/lonk.patch
git diff --check
```

## License

MIT, see [LICENSE](LICENSE). The patch modifies MacNativeGames, which is also MIT
(Copyright (c) 2026 MacNativeGames contributors), see [NOTICE](NOTICE).
