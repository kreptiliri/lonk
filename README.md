# Lonk

A second Link for *Tears of the Kingdom*. He lives in your world, follows you around, and does his own thing: he copies
your jumps, picks fights he can't finish, hides from you, dresses like you, and brings you a pepper when you're cold.

The goal is a real clone: a Link who walks, reacts, picks fights, gets in trouble and survives everything, with a mind
of his own. What exists today is a body in the world, moving and reacting on its own, driven by a simple brain.
Everything is still being tested.

Runs on the [MacNativeGames](https://github.com/ly05010419/MacNativeGames) native macOS port, game version 1.4.3.

## Where he's at

- **He has a body, Link's own.** Link himself can't be spawned twice, so he's the Link from the inventory screen, which
  I spawn with the game's own actor manager. That one looked invisible outside the menu, but it turned out he was just
  teleporting himself to the middle of the map every frame. Pinned next to you, he's there.
- **He gets dressed.** Hair, his Zonai arm, clothes and weapons are all separate pieces of equipment in this game, and
  the inventory Link never puts any on outside the menu. He dresses himself the way the pause menu does: his ponytail,
  his arm and his underwear (his look), or, as your twin, your exact outfit with your sword, bow and shield on his back.
  The game drags every piece back into the menu's 3D scene each frame, so he pulls them back out each frame.
- **He runs and sprints** with Link's own animations, at Link's own speeds, over the real ground (physics raycasts, so
  sky islands, caves and bridges count), around walls, off ledges after you, and up onto them when you're up there.
- **His feet stand on the ground** (new): his own foot IK. The game's needs physics his body doesn't have, so each frame
  the mod bends his knees in the bone matrices the game draws him with: his feet land on the slope instead of in it.
  Uphill his walk and run blend into Link's own slope clips (longer, slower steps), as yours do.
- **He sees.** A ring of rays tells him what's around him: enemies, you, things in the way. He also reads what you're
  doing from your own animation commands.
- **He swims** (new): into the water after you, with Link's swim stroke at your height, treading water when you stop,
  and out onto the bank after you.
- **He climbs** (new): up the wall after you, 1.5 m to your side and a bit below, with Link's own climbs up, down,
  left, right and hanging still, his hands and feet on the wall (fitted from where the game draws them). He jumps when
  you climb-jump, pulls himself over the top with Link's pull-up, steps off onto a ledge partway up when you do, and
  drops when you let go. **Gliding** down with you is in too, still being tested.
- **A recorder for bug hunting** (new): the last 15 s of both Links, every frame, written to a file by
  `survey lonk mark` or the panel's "that was weird" button; glitch alarms log parts inside walls, snaps, spins and
  frozen clips as they happen. `survey lonk shake on` measures flicker: how hard each part of both Links jerks, every frame.
- **A whole-session recorder** (new, off unless you start the game with `TOTK_LONK_OBS=1`, or `survey lonk obs on`):
  every frame of both Links (all 127 bones), your keys, mouse and camera, what you both hold, the rock around you
  (scanned in 3D) and what's nearby, into one file per game run. `tools/observatory/lens.py` reads it back: `odd`
  lists what was most unlike your Link at a moment, `find in rock` finds where he was inside rock, `compare
  feet|turns|bounce|jumps` measures him against you over a whole session, `slice`/`top` draw the rock round him.
  `live.py` writes a short running log while you play. ~120 MB an hour at 30 fps.
- **He doesn't stay gone.** You die, he's back a couple of seconds after you are.
- **He has a (small) brain.** Every few seconds he decides what to do, and what you're doing changes his dice: on the
  move he sticks with you, standing around he plays.

| Mood | What he does |
|---|---|
| stalk | walks up and stares at you from a step away |
| buddy | walks beside you at your pace (your run or your sprint), looking where you look; gets bored when you stand still |
| block | sprints into your path, overtaking round your side, and stays in front of you facing you |
| gift | drops something at your feet (an apple, a fish, a monster part, a bomb barrel; a pepper if you're freezing, a hydromelon if you're too hot), celebrates, and runs |
| behind | is suddenly standing right behind you, and startles if you turn around |
| wander | strolls off somewhere he can actually get to, then looks around, looks at the sky or has a snack |
| hide | runs off to a spot you can't see; find him and he bolts, give up and so does he |
| race | (new, while you're running) "race you!": a finish 45 m ahead on a clear run, he races you to it at about your pace; first there he hops for joy, beaten he sulks. Set from the panel, he waits beside you till you set off |
| fight | (when he sees an enemy) sprints at it, plants a bomb barrel next to it, panics and runs; lighting it is your job |
| duel | 1v1 sparring mood (from the panel or `survey lonk duel`). Hold ZL to lock onto Lonk in this mood only. He guards, strafes, blocks melee combos and stops incoming arrows, guard-breaks after rapid hits, parries telegraphed charges and mixes combos, dash cuts, jumping attacks and spins with evasive steps. At 10% life or less he runs off, eats an apple and comes back. His hidden life starts at your current life |

And whatever the mood, he watches you:

- while targeting, he faces your opponent, strafes, backs up and copies your side hops and backflips. If he can't see the target, he faces the same way you do.
- he mirrors your one-handed sword and blunt-weapon combos (wind-ups, finisher turns, sprint cuts, jump attacks, and stationary or walking charged spins) and your two-handed swings, charged spins, jumps and slams.
- he mirrors your bow: carries it at rest and on the move, aims while walking or in mid-air, nocks and fires real recoverable arrows, and copies fused materials onto his own arrows without spending yours.
- he copies your crouch, slow walk, quick sneak and low hop. Under a low ceiling he follows your recent footsteps and checks for room to stand. Tight corners can still catch him.
- he jumps when you jump or flip, higher on the run and higher still sprinting
- you get hit: he startles
- you swing your sword at him: he walks off a couple of metres, turns round and gets back at you (drops something
  gross at your feet, sometimes a bomb barrel; has a snack; or makes a face or does a victory dance), then comes back
- you fight something he's seen: he runs up and can damage it with his own weapon
- you whistle: he comes running; whistle again right after and he stays put till your next whistle
- you take out your camera: he photobombs it (runs into the shot and dances; in a selfie, he's behind your shoulder)
- you open a chest or cook something great: he celebrates; you cook something bad: he's grossed out
- you climb: he climbs the wall after you; you glide: he glides down after you
- you're up on something he can't walk to: a ledge up to about 1.2 m he hops, anything higher he climbs (and pulls
  himself over the top to you)
- shove him enough and he sulks

## Where he's going

- Doing things, not just reacting: real hits when he fights beside you (he only swings so far), better climbing and
  gliding (first versions are in), using items, breaking stuff
- Never dying, whatever you do to him
- A smarter brain (maybe one that talks)
- Couple outfits of his own (any armor set already works: `survey lonk outfit froggy`)

None of this is promised, it's what I'm working toward.

## What I built

Only my own code is here: runtime sources, an integration patch and tools. No game files, keys or extracted game
data. You need your own legally dumped copy of the game, like the port itself does.

- [src/](src/): the C runtime. See [Runtime layout](#runtime-layout).
- `patches/lonk.patch`: the ordered includes in `world_survey.c` and address definitions in `game_version.h`.
- `patches/BASE_COMMIT`: the MacNativeGames commit the patch applies to.
- `apply.sh`: applies the patch and copies the modules into `games/totk/runtime/lonk/`.
- `mod/make_mod.py`: builds his animation mod from your own game files (nothing from the game is in this repo).
- `tools/plugin.sh`: builds his code as a hot-reload plugin (see below).
- `tools/lonk_panel.swift`: a floating control panel (see below).
- `tools/observatory/`: the readers for the whole-session recordings (`lens.py`, python 3, nothing to install).
- `docs/how-it-works.md`: the reverse-engineering notes. How I found the spawn function in 1.4.3, how he gets dressed,
  how an inventory Link learned to run, how he finds the ground and sees enemies.

## Trying it

He only runs in the port's test mode, on a copy of your save.

1. Build MacNativeGames' TotK app at the commit in `patches/BASE_COMMIT`.
2. `./apply.sh /path/to/MacNativeGames`, then rebuild.
3. Build the animation mod: `python3 mod/make_mod.py /path/to/MacNativeGames <MacNativeGames build>/extracted/v143/romfs
   /path/to/dt-12345/asb <mod folder>` (needs [dt-12345/asb](https://github.com/dt-12345/asb) and
   `pip install zstandard mmh3`).
4. Start a test session with `TOTK_SURVEY=1`, `TOTK_SLOT_OWNER=<anything but user>`,
   `TOTK_PROFILE_DIR=<a copy of your save folder>`, `TOTK_INPUT_FILE=<commands.txt>` and `TOTK_ROMFS_MODS=<mod folder>`.
5. Load your save and add this line to the commands file:

```
survey lonk start
```

That spawns him 4 m in front of you and runs his brain (for 1000 hours). `survey lonk start stalk` (or any mood)
spawns him already in that mood instead, with the brain off. Send `twin` / `nobuddy` before `start` so they're set
from his first frame.

### Commands

| Command | |
|---|---|
| `survey lonk start [mood]` | spawn him and start his brain, or spawn him straight into one mood (brain off) |
| `survey lonk twin` / `survey lonk naked` | dress him like you (and follow your changes, fused weapons included) / back to his underwear |
| `survey lonk outfit <set\|random>` | a whole armor set: `hylian`, `wild`, `zora`, `desert`, `snowquill`, `flamebreaker`, `stealth`, `climbing`, `radiant`, `soldier`, `rubber`, `barbarian`, `royal`, `glide`, `froggy`, `miner`, `ember`, `charged`, `frostbite`, `mystic`, `zonaite`, `awakening`, `depths`, `yiga` |
| `survey lonk ff auto\|on\|off\|status` | Auto enables friendly fire in duel. On and off override melee in all moods. Only duel lets him aim plain arrows at you, and only with friendly fire enabled. Use off for safe practice. Also available under More in the panel. |
| `survey lonk <mood> <frames>` | force a mood: `stalk`, `buddy`, `duel`, `block`, `behind`, `wander`, `gift`, `flee`, `fight`, `hide`, `race` |
| `survey lonk hit [gift\|eat\|silly]` | as if you'd swung at him (any reaction, or that one) |
| `survey lonk emote <name>` | `look`, `lookup`, `eat`, `meal` (the same as `eat` now), `yuck`, `jump`, `sulk`, `surprise` |
| `survey lonk mark [note]` | write the last 15 s of both Links to `~/Library/Logs/MacNativeGames/lonk_mark_<time>.txt` (also the panel's "that was weird"); `survey lonk alarms on\|off`, `survey lonk rec on\|off` |
| `survey lonk obs [on\|off]` | the whole-session recorder: status, or turn it on/off (`~/Library/Logs/MacNativeGames/lonk_session_<time>.obs`, read with `tools/observatory/lens.py`) |
| `survey lonk testclimb <up m> <sideways m>` / `off` | put him on the nearest wall near you and hold him there (a test); `survey lonk testjump` makes him climb-jump |
| `survey lonk pose <swim\|tread\|climb\|cling\|glide\|swing\|off>` | play one of the new loops where he stands for 5 s, to look at it (needs the mod rebuilt) |
| `survey lonk swim <lift> <tread lift> <tilt> <push>` | tune his swimming: how much higher he swims (1.5 m) and treads water (0) than his feet 1.4 m under the surface, degrees head up (0), how much his speed surges with each stroke (0.35) |
| `survey lonk drawat\|putat <0..1>` | when, in his draw / put-away clip, the weapon reaches his hand / his back |
| `survey lonk goto <right> <forward> [m/s]` | send him somewhere (metres from you) |
| `survey lonk nobuddy` / `survey lonk buddyok` | he stops / starts picking buddy mode himself (your whistle still calls him) |
| `survey lonk nostalk` / `survey lonk stalkok` | he stops / starts picking stalk mode himself |
| `survey lonk stop` | stop his brain |
| `survey equip <slot> <Name> [dye]` | put one piece on him (0 weapon, 7 bow, 8 shield, 9 head, 10 upper, 11 lower; `-` copies yours) |
| `survey spawn prop <Name> [forward [sideways [up]]]` | spawn something on its own (an enemy, to watch him pick a fight) |
| `survey lonk trace` | log his and your positions (and a binary trace next to the log) |

### A control panel instead of the commands file

`tools/lonk_panel.swift` is a small floating panel: "that was weird", spawn and stop as buttons, and four dropdowns for
the rest (Mood: the brain or one mood; Emote: the emotes and "hit him"; Looks: twin / naked / an outfit; More: the new
loops and his dice). It writes the same lines to the commands file and shows his two newest log lines. It stays on top of the game, even in full screen, and doesn't take the
keyboard: release the mouse from the camera (the `` ` `` key), click, and play on.

```
swiftc -O tools/lonk_panel.swift -o lonk_panel
./lonk_panel <commands.txt>
```

### Changing him without rebuilding the app

Rebuilding the app takes minutes. Start the test session with `TOTK_LONK_PLUGIN=<path>/lonk.dylib` as well, then after
each change to the installed or linked runtime run `tools/plugin.sh /path/to/MacNativeGames <MacNativeGames build> <path>/lonk.dylib`
(about a second). The running game picks it up within half a second and swaps his code without a restart. He doesn't
even notice: his state (where he is, his mood, his clothes) carries over, variable by variable. `survey reload` forces a
reload.

## Known issues

- Gliding is new and not yet tried in real play. If he gets stranded (far above or below you, far away and getting
  nowhere, stuck, fallen 8 m below you) for 3 seconds, he pops back next to you.
- Climbing: he slides onto the wall rather than grabbing it the way you do. Landing after a long drop, a foot can sink
  into the floor for a moment. On steep slopes he sometimes finds no room beside you and walks right behind you.
- Swimming, his stroke is smooth (yours surges as you pull), and from swimming to treading water his pose changes at
  once (yours blends).
- He steers with a knee-high probe: thin things (trees, fences) can still slip through, and anything knee high or lower
  he just walks over.
- As your twin he only reaches for his weapons standing still; moving, they just switch between his back and his hands.
- As your twin he holds a two-hander in one hand when he stands still (his tree has no two-handed idle; it looks tough, so
  it stays). He raises his shield in front of him while targeting, even with your sword put away. Outside `duel` his
  guard is pose-only. In `duel` he blocks your swings, stops incoming arrows and accepts ZL lock-on. **His melee hits
  and duel arrows can kill you** with friendly fire enabled (native Flurry Rush doesn't trigger on his swings yet).
  White weapon swing trails and ground impact sparks are not wired yet.
- Spear attacks aren't mirrored yet, and his armed spear run plays the upper-body clip whole-body (no leg stride).
- As your twin he's in his underwear for about half a second after he spawns, until his clothes are on.
- On slopes his feet sit like yours now (measured), but only uphill does he switch to the slope clips: downhill, and with
  his weapons out, he keeps his flat walk and run. On ground steeper than about 50 degrees he still just runs, where your
  Link climbs.
- With the mod installed, the inventory Link's "holding items up" pose plays a walk instead.
- With the mod installed, the inventory Link runs, sprints, celebrates, startles or eats in the pause menu when you hold
  a weapon.

## Runtime layout

Both the app and plugin compile `world_survey.c` as one translation unit. Its include order keeps static helpers visible and preserves the `KEEP` variables used for hot reload. Compile only the entry point.

| Module | What to look for |
| --- | --- |
| [state.c](src/state.c) | Shared state, initialization, spawning and trails |
| [physics.c](src/physics.c) | Engine calls, raycasts and actor queries |
| [body.c](src/body.c) | Bones, foot IK, pose diagnostics and input probes |
| [animation.c](src/animation.c) | Dive paths, inspection commands, animation slots and moods |
| [gear.c](src/gear.c) | Placement, dressing, weapon links and draw state |
| [combat.c](src/combat.c) | Arrows, fuse, native melee, duel contacts and movement helpers |
| [step.c](src/step.c) | The complete per-frame `lonk_step` function |
| [recorder.c](src/recorder.c) | Frame capture, marks and alarms |
| [survey.c](src/survey.c) | Commands, tick dispatch and plugin reload |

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
