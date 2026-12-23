# How Lonk works

There's no source code for the game. MacNativeGames runs the original ARM64 code natively and replaces the console's
OS, graphics and input underneath it, so everything here is about finding the right function in the binary and
calling it ourselves. Addresses are for 1.4.3 (`main` offsets) unless they say otherwise.

## Spawning

`engine::actor::ActorMgr::requestCreateActorAsync` creates any actor by name, the same way the game does. Its 1.0.0
address comes from [totk-lotuskit](https://github.com/aquacluck/totk-lotuskit)'s symbols (`0xa5fdf8`). For 1.4.3 it
was found by matching instead of guessing:

- five functions use the strings `Pack/Actor/`, `.pack` and `ActorMgr`
- only one has 1.0.0's entry (same register saves, `ldr [x29,#0x68]` then `ldrb [x0,#0xe1]`) and reads the same
  `CreateArg` fields (`+0x48..+0x88`): `0x599670`
- 87 of its 108 callers load `ActorMgr::sInstance` through one GOT slot, as 87 of 105 do in 1.0.0: `0x3ad7450`

`CreateArg` is 0x98 bytes (layout from lotuskit): position, a row-major rotation, scale, flags, and
`transform_flags = 7` to use all three. The actor shows up in the returned `PreActor` 2 to 3 frames later.
The patch checks the first ten instruction words before calling anything, and logs instead of calling if they differ.

## Picking a body

`Player` crashes when spawned twice. The armor-shop mannequins `Mannequin_001_Head`, `_Upper` and `_Lower` render in
the world, and stacked on one spot they look like a Link with nobody inside. That was the first body.

`PouchPlayer`, the inventory Link, uses the same model and animations as the real one. It spawns into the world scene
with its draw masks already on, and looked invisible only because it moves itself to (0, 0, 0) every frame. Setting
its transform every frame like any other piece makes it show up. Nothing ever starts its animation outside the menu,
so the patch starts it itself, the way the game's own C++ callers do: a 0x30-byte request
`{actor, name, slot 0, rate 1, -1, -1, 1}` passed to `0x4dc628`.

I used to borrow the menu's equip poses for walking and running. Then you'd open `+`, try on a
weapon and get one of his strides. Now I spawn only `zzLonkActor`. [make_mod.py](../mod/make_mod.py)
builds him from your dump in eight RomFS files.

- Three belong to him alone. His actor pack has its own shooter, his ASB has the edited animation
  tree and his BAEV is a copy of the original animation events under his name.
- Two RSDB tables, `ActorInfo` and `GameActorInfo`, each get a copy of the inventory actor's row
  under the new name.
- Both actors still use `PauseMenuPlayer`. I extend its effects in `ELink2` and sounds in `SLink2`,
  then update the resource size table (`RESTBL`).

That leaves the stock `PouchPlayer` pack, tree and events untouched. The equip preview still uses
all three. When I talk about changing a menu node below, it's in Lonk's copy.

## Walking and running

PouchPlayer's ASB (`AS/PouchPlayer.root.asb`) has twelve commands and only one of them moves the whole body: the pause
menu's `PauseMenuWait`. For a long time Lonk only ever got `FaceDefault` (which the game starts itself, face only) and
`Nml_Wait` (not a command at all: the request is accepted and does nothing), so he stood in his rest pose, which looks
like an idle. His skeleton was fine all along.

`PauseMenuWait` starts with a selector on the ASB blackboard int `HoldAnimationType` (the weapon he holds in the menu):
1 to 5 go to the weapon poses, anything else to the plain idle, which picks cold, normal, hot or tired from the
blackboard's `Temperature` and `Stamina`. The menu's AI node `ExecutePouchPlayerSetASBBParameter` (`0x241cc08`) writes
those two (and `Burning`, `ShieldEquip`, `Arrow`, `Carrying`, `Size`...) every frame from your state: `Temperature` is -1
when you're cold, 1 when hot, from flags at `[[main+0x395ea40]]+0x658` (the GOT slot is `0x395ea40`; Ghidra calls it
`DAT_03a5ea40`). The game writes `HoldAnimationType` too, from the weapon in your hands as far as I can tell (twins gave
him your sword): I only found out because skipping our write for a few frames made him play his last emote again. So:

- the RomFS mod (`mod/make_mod.py`, built with [dt-12345/asb](https://github.com/dt-12345/asb)) points the selector's
  cases 1 to 5 (renumbered 11 to 15, below) straight at five of the menu's weapon-equip clips (only reachable from those cases), renamed to
  `Nml_Move_Walk`, `Nml_Move_Run`, `Nml_Move_Dash`, `Demo_Get_Cooking_VeryGood` (a dance, no longer used: it looked
  broken; he hops instead) and
  `Fall_Loop`.
  PouchPlayer already loads all of Link's animations.
- the patch plays `PauseMenuWait` once (in his body's slot, 1: slot 0 is his face, and starting it there took his
  face's place) and then sets `HoldAnimationType` every frame, after the game, through the blackboard's vtable `+0x30`
  (int by name; string `+0x28`, float `+0x38`, bool `+0x40`): `set(bb, &{"HoldAnimationType", 0}, value)`, the
  blackboard being `[as+0x40]` (`as` = his animation state, the chain `0xba8ed0` walks). Standing, he's the plain idle,
  so he shivers in the snow and sweats in the heat by himself.
- idle, walk below 4 m/s, run below 7.3, sprint above, at Link's own speeds measured from a trace (5.7 running, 9
  sprinting). With a speed dish your run went 6.1 (the sprint stayed 9), so stalking or behind you he runs at your speed
  when it's above his own (up to 1.3x; I checked it in game). Link's tree fades the walk into the run between 2.9 and 5.6 m/s; Lonk switches at 4. (He had no walk
  for a while: keeping your walking pace on the run clip looked like running while holding back.) The clip's rate
  (`slot+0xd0`) is the one Link's own tree uses (its frame controllers: walk 0.9, run 1.5, sprint 1.75), scaled by
  his speed against Link's. Matching his steps to the ground by measurement instead came out at 1.1 to 1.2, and
  I saw it: a bit slow.
- he speeds up and brakes like Link: from my own runs in the traces, standing to 7.5 m/s takes about 6 frames
  and a 9.9 m/s sprint stops in about 13, so 60 m/s² up and 45 down, braking in time to stop at his stop distance
  (v² = 2 x braking x the room left). The gait comes from the speed he means to go, not his measured one: that lagged
  20 frames, held another 12, and he ran on the spot for half a second after every stop. Braking to a stop, he goes to
  the idle at once (Link's brake starts as soon as you let go), and its fade ends about when he stops. Between run and
  sprint a new gait still holds for 12 frames; to start or stop, 2.
- your sprint counts after a tenth of a second at sprint speed (over 6.7 m/s: on the Great Sky Island it measures
  7.0 to 7.4, and at the old line, 7.6, he ran his run clip at sprint speed beside you; your run is 5.7, 6.1 with a
  speed dish). Waiting for your half-second average
  left him a second in his run clip at nearly double speed. Up stairs everyone is slower along the ground (in my trace
  your run went 4.3 m/s and your sprint 6.5, under the line), so your speed is scaled up by how fast you climb, averaged
  over half a second so a jump doesn't count: both come out about as on the flat. Beside you (buddy) his gait follows
  your run or sprint with no 12-frame hold.

The first version drove `Temperature` instead (cold idle = walk). Fighting the menu's node over it every frame flipped
him between the idle and the walk, and each flip restarted the walk: a few steps, snap back, again. He also blushed
and puffed cold breath in warm caves, since that comes with the cold idle node.

The moves carry him forward inside the clip (root motion, in the `Root` bone): over one loop his body runs about 3 m
ahead of where he's put, then snaps back when the clip loops. The real Player's movement absorbs that; nothing does for
him. For days the patch undid it: placed him behind his spot by (metres per loop) x (loop position at `slot+0x1e0`),
first with metres by eye, then measured (3.04 run, 3.09 sprint), then fading with the game's own blend weight
(`slot+0x184`, 10 frames eased) at every switch. Every version still snapped now and then on a stop, because the game's
blend of two moving clips can't be seen from outside, only guessed.

So the mod removes the drift instead. PouchPlayer's tree has bone blenders (two children: the first drives the bones in
its bone group, the second everything else), and Link's own tree has a bone group for just his top bone, `Skl_Root`. The
mod puts the one free blender (node 340, an unused bow pose) over all of `PauseMenuWait`: `Skl_Root` and `Root` come
from a standing clip (`Nml_Wait`), the rest from his tree. Its bone group is the Lift group (only for carrying things),
weighted on those two bones alone. Two things to get right: a bone group's own default weight (`Unknown`) covers the
bones it doesn't list, and Lift's was 1 (his arms took the standing pose: he ran like Naruto, hands straight behind
him); and `Skl_Root` alone left the drift in, it's in `Root`. No more cancelling in the patch, no more snaps.

A second blender does the same over the `UseItem` command (his emotes and his take-off): the take-off clip lifts `Root`
like a real jump, and that came on top of the patch's own jump physics, so he went up twice as high. It's node 229, a
blender only reachable from an idle branch's weapon cases 2 and 3, which the idle never sees (2 and 3 are his run and
sprint, straight from the root), with 340's settings copied over. Traced: his jump is 0.65 m and 0.38 s, yours 0.63 m
and 0.40 s.

With that blender over `UseItem`, the game stopped ending his emotes: it fades him back to `PauseMenuWait` when the
command's clip is done, and the blender's standing side is a loop that never ends. He held each emote's last pose until
a backup timer ran out (a startle: 0.7 s of clip, 5.5 s in all). Now an emote also ends when its clip has sat at its
last frame (loop position 1) for two frames. And shoved in the middle of one, he lets it go and steps out of your way,
instead of sliding along in its pose.

`Root` also carries the run's bounce, so without it he ran level, "pressed". The patch puts the bounce back: twice a
stride on his loop, 4 cm (by eye), less on the walk; the sprint keeps its own in other bones. `survey lonk bob
<metres> <phase>` changes it while playing.

Switching between run and sprint still made a little snip: the new clip started its loop from 0, so his body jumped
back by however far into the old loop he was. The Player's own run and dash leaves avoid that with "InitialFrame"
nodes (start where the previous animation was in its loop). Two of PouchPlayer's leaves have one too, but it did
nothing here (the loop still restarted, measured in the trace). What works is the command's first node's `Is Sync`:
with it on, every switch keeps the loop phase (normalized), and the trace shows the loop running straight through run
-> sprint -> run. Only a command's first node can do it (those are the only selectors with Sync Controls), and it
reaches through everything below, so anything else under it starts wherever his loop was. (It still works with the
bone blender over it: in the trace a sprint -> run switch carries on from the sprint's loop position.) (That's why the emotes are
a command of their own now, below.)

More emotes than slots: the selector only has cases 1 to 5, and adding cases crashes. But PouchPlayer has a second
full-body command, `UseItem`: a selector on the blackboard *string* `UseItem` (eat food, eat a meal, eat a skewer, eat
something gross, drink, use a fairy...), one clip each. The menu's AI never writes that string (it writes `Arrow`,
through the setter at vtable `+0x28`), so the patch picks his emote with it: three eating clips stay as they are (a
bite, a meal, a gross one; the meal is his weapon draw now, below), and five get renamed: `DemoLookAround` (his look around), `DemoLookUp`, `Nml_Wait_Jump` (his
take-off), `Demo_Get_Cooking_Bad` (a sulk) and `Demo_Surprise` (his startle). For an emote the patch starts the
`UseItem` command in his body's slot (the request names the slot: `0x4dc628` writes the rate to
`[as+0x20] + slot x 0x48 + 0xd0` and starts the command there). A command of its own starts at its first frame at once
(traced: frame 0.7 of 29); when the clip's done, the game fades him back to `PauseMenuWait` by itself (the ASB's
`UseItem` -> `PauseMenuWait` transition, 10 frames), and that's when the emote ends. Before, the emotes went through
`PauseMenuWait`'s case 1, under the root's sync: each one waited up to 40 frames for his loop to come round (running on
the spot), an emote that started at the very end of a loop played only its last frame, and a look around was a second of
clip and three of standing in its last pose. His face follows on its own: the game switches his face slot to
`FaceUseItem`, the eating expressions.

## Time

The game animates by real time, and it doesn't always run at 60 frames a second: on the sky island it ran at about 40.
Lonk used to count 1/60 of a second a frame, so there he moved at two thirds of his speed under legs going at full
speed, and fell at less than half his gravity. Now his speed, braking, jumps, falls, turning and smoothing use the
frame's real length, read off his own clip clock: `+0x1ec` counts the frame's real time in 30ths of a second, whatever
rate we set (checked by tripling the rate). It's steadier than the wall clock between two of our frames (23 to 25 ms
where the wall clock said 17 to 37). His timers (moods, emotes, cooldowns, "lost for 3 seconds") count real 60ths of a
second too. A standing jump at 40 frames a second: 0.46 s in the air, 0.63 m up (Link's: 0.4 s, 0.64 m).

Once I opened the menu for three seconds and he ran 6 m with his legs frozen. Now I check who's
running before moving him. The actors must still have their own IDs, models, animation controllers and
blackboards and share the world scene. I wait for the player's animation clock to change twice before
resuming writes, timers and respawns. Then I take fresh movement samples. A movie can stop that clock too.

The pause check keeps him still while you try on gear. The equip poses come from the stock
`PouchPlayer` tree. Only `zzLonkActor` uses the repurposed weapon branches, so the `+` menu
shows the original equip animations again.

He watches the player's animation slots the same way his own are read (`[as+0x20]`, 0x48 apart, the command's name at
`+0x10`): slot 0 is the body (`Wait`, `Move`, `Jump`, `Land`...), slot 4 the face, then skin colour and the Zonai arm.
Slots 0 to 3 are the body (the lower body, the upper body and two more; an action can play in one or several: the
whistle, `HorseCall`, only plays in slot 1). When one of them changes he reacts: `Jump`, `BackFlip`, `SideStep`,
`FrontRoll` (copycat jump), `Damage*`, `Freeze`, `Eaten` (startle), `CutS1`..`CutS4`, `CutSF`, `CutDash`, `ChargeAttack*`
within 3 m and facing him (he's mad, below), `HorseCall` (he comes: buddy mode), `OpenTreasureBox*`, `Get`,
`GetCookingGood/VeryGood` (a hop), `GetCookingBad` (yuck), `Climb*`, `ParasailGlide` (glide),
`UltraHandStart`, `LookAround*`, `Talk`, `TalkHello` (looks around). The names come from the Player's ASB command list (532 of them). Tested: jump, a
spawned Bokoblin hitting the player (`DamageL`, `DamageS`), the whistle, and a sword swing at him (`CutS1`).

The copycat jump: on the player's `Jump`, Lonk starts the jump clip, and once it's actually playing his feet get 6.4 m/s upwards and the falling code does the rest:
0.64 m up, 0.4 s in the air, like Link's own (traced frame by frame from the player's height: that takes gravity of
32 m/s², about 3 times the real thing; with real gravity he floated for a second and I noticed straight away,
and my first, coarser measurement still had him a little high). He takes off on the same frame as you. Shoved for 1.5 seconds (you within 1.2 m, moving), he sulks.

Floor rays: the filter I copied from the game's cliff check (`0xfffcffff00000011`) also hits big invisible volumes
(bit 4 of the low word). The Temple of Time's hall sits inside a 15 m tall one, so every floor ray "hit" right where it
started and he climbed to its top. The low word is now `1`, and a hit right at a ray's start counts as no floor.
`survey raylayers <hex>` tries others, and `survey height` logs the hit record.

### Room for more animations

For his first walk I got away with renaming clips. I tried adding one more node, an exact copy of
one he already had, and he crashed as he spawned. For a long time I thought I had 404 nodes to
play with. I spent quite a bit of time finding two that did the same thing so I could have one back.

I finally went through `as::Model::initialize`. It reads the node count from the ASB and allocates
an 8-byte pointer and 32 bytes of working space for each node. I'd run his `sead::FrameHeap` out
of room. Now [make_mod.py](../mod/make_mod.py) gives the ASB its size rounded up to 32 bytes,
plus 40 bytes per node and another 8,192 bytes in `ResourceSizeTable`.

With that change `lonkmod63` spawned cleanly with 433 nodes. I kept nodes `0..403` in place and
the same `.baev`, and gave the `Temperature` selector 29 more choices pointing at the new nodes.
Seventeen are for a spear (`3070–3086`). The other twelve are for riding pillion (`3090–3101`),
from sitting still with his hands off the reins to leaning into turns and getting off three ways.
On a live `GameRomHorse*` mount, the horse's ground-level `ACTOR_POS` shifts nearly a metre against
the animated saddle during gallop, so pillion anchors directly to Link's live saddle root along the
horse's basis with a stutter-proof one-frame lead and keeps straight gallops on the upright
hands-free `A_Pose_Horse_No_Rein_Gear_2` clip (`3092`) scaled up in rate.

## Dressing him

The real Player dresses itself when its `EquipmentUser` component starts (`0xc45d8c`), but only if a parameter that
reads like `IsPouchUser` is set, which it isn't for `PouchPlayer`. That one waits for the pause menu's AI node
`OneShotChangeEquipmentForPouch` to dress it, so outside the menu he had no hair, no clothes and no right arm.

The patch dresses him the same way the menu does, 60 frames after he spawns:

- `eu = 0xcbffa0(actor)` is his EquipmentUser (`[[actor+0x228]+0x230]`).
- `0x1b6cd78(eu, slot, &name, -1, 0, 0)` equips one slot. `name` points at a `const char*`, and an empty name means
  "dress like the player", or the defaults when the game decides the player wears nothing: `Armor_999_Head` (the
  hair), `Armor_Default_Upper` and `Armor_Default_Lower`.
- Slots 9, 10 and 11 are head, upper and lower. The Zonai arm is slot 19 ("Extra"), `PlayerRaulHand`, the same thing the
  real Player equips on itself at startup.
- The pieces are separate actors, spawned asynchronously; `0x1b7be9c(eu)` turns nonzero when they're all in. Their
  ActorLinks are at `eu+0xe0+(slot-9)*0x18`, read with `0x1afbe4` (it returns `{actor, holds a reference}`).
- A pouch user's pieces are made for the menu's model scene, so each one is bound to the world scene like the body.
  The game binds them back to the menu's scene every frame (all four pieces, every frame), so the patch rebinds them
  every frame for as long as he's around. Rebinding only for the first 10 seconds made his legs and arm flash and then
  vanish.

Real armor works too, since the pieces get put back in the world scene every frame. The night before, I'd only rebound
them once, and every real piece was invisible (he turned into a floating face, since a piece also hides the body under it),
while the defaults drew. I'd written it up as the big open problem: a real piece is its own model (with cloth, helper bones
and an AS for the cold-skin colour), while `Armor_Default_*` is a plain model, so I suspected its skeleton only got posed
in the menu. When I tried again tonight, the Hylian trousers, tunic and hood drew right away, and moved with his run.
Whatever the menu scene was doing to them, it was the same fight as the flashing legs.

So `survey lonk twin` gives you matching outfits: it equips slots 9 to 11 with an empty name, which the game reads as
"whatever the player has on" (the reason his first outfit was a floating head). When he first appeared I could see him in
his underwear while the equipment loaded. Now I save his draw masks as soon as I find him and hide
him while I dress him. I check that the pieces are there and bound to the world before restoring the
masks. In two recorded spawns that took five frames. I can't see what rendered before I found him.

Outfits: every armor set uses one number for its three pieces (`Armor_1046_Head/Upper/Lower` is the froggy set), and the
names come from the game's own text (`Mals/USen.Product.142.sarc.zs`, `ActorMsg/PouchContent.msbt`, `Armor_*_Name`).
Some names appear under several numbers (upgraded copies), so `survey lonk outfit` uses the lowest one of each. An
outfit is only his clothes: he keeps copying your weapons (out of twins his weapons hid and their fused parts floated on
alone). `survey lonk naked` hides the fused parts with his weapons.

Weapons work the same way: slots 0 (weapon), 7 (bow) and 8 (shield), and the empty name copies yours. The game adds the
sheath and the quiver by itself. All of an equipment user's pieces sit in one array of ActorLinks from `eu+0x20`, 0x18
apart, in their own order (weapon 0, bow 3, shield 4, head 8, upper 9, lower 10, sheath 11, quiver 14, the arm 18; found
with `survey peek euscan`), and every one of them gets put back in the world scene each frame, like the clothes. Without
that, the weapons were the ones that showed up near his legs the first night.

His weapons came out drawn whenever he moved: the menu's AI reads `HoldAnimationType` as the type of weapon he holds,
and his walk, run, sprint, party and fall were cases 1 to 5, so moving, the menu drew his sword and shield for him
(standing, at 0, they went back on his back). The mod moves his clips to cases 11 to 15, which the menu doesn't know,
and the patch adds the 10: they stay on his back. (The menu's own sheathe is `OneShotChangeDrawnSwordStateForPouchPlayer`,
run method `0x2507a80`: with nothing held it calls `0x4f5194(eu, link, 0)` on the weapon (0), the shield (4) and the bow
(3); `survey lonk sheathe` does the same: it changed their states, not where his sword was.)

As your twin he draws when you draw and puts them away when you do: each frame, his weapon (0) and shield (4) follow
yours, through the game's own draw `0x4f5700(eu, link)` and put-away `0x4f5194(eu, link, 0)`, checked with
`0x3e322c(eu, link)` (is it drawn). The shield follows link 4 independently, so holding ZL with a sheathed
sword brings out his shield without triggering a sword draw. The weapon alone controls his reach animation and armed
poses. If your shield stays on your back with a two-hander, his stays there too. Standing with a two-hander out he holds it in one hand (his tree has no
two-handed idle): I like it, it stays.

Fused weapons: the equip with an empty name already reads your fuse from the pouch (`0x1b7c3f4` sets
`Equipment_Attachment` and `Equipment_AttachmentLife` on the new weapon), and his weapon makes its part and holds it on
the blade. But the part's model stays in the menu's scene like all his pieces, and it isn't one of his equipment user's
links, and his weapon doesn't point at it. What finds it: every actor sits in one tree sorted by a creation number
(the node at `actor+0x390`: two children, the parent with flag bits, the number in the low 32 bits of `+0x3a8`), and a
weapon makes its part just after itself (your sword d86c, its rock d86d; his d86f, d870). When all three are made at
once the parts come after all three, so the patch takes the actors numbered up to 8 after his weapon, bow or shield,
within 3 m of it (a spear's part sits 2.3 m from its grip), not his own pieces, still in the menu's scene, and moves
them into the world each frame. Read only (the tree walk never calls the game). Tested: rock, horns, monster parts,
on swords, spears, two-handers and shields. The search is a few hundred small memory reads, so it isn't done every
frame: one of the three every 5 frames, and at once when his weapon, bow or shield changes (done every frame it was
3 of his 3.4 ms a frame).

Fusing keeps a weapon's name. I used to guess what changed by looking at the loose parts near your
weapons. Now I read the equipped entry in each pouch category. I compare `ColorVariation` for armor
and `Combined.Name` for the sword or shield as well as the item's name. Two matching reads of a change
let me copy just that slot. I keep the actor identities of the parts I moved into the world so an old
horn can go back into the menu scene without taking its replacement with it. I've checked a rock on a
sword. I still want a dye-only change and a quick swap between two identically named weapons in play.

I check the part before I ask for the copy. Only three frozen items pass the shield check. For a
powered shield he gets the bare shield. Devices and bombs on a melee weapon get the bare weapon too.

For swimming, climbing and gliding the mod adds five whole-body loops, `Swim_Move_Slow_F`, `Swim_Wait`,
`Climb_Wall_Move_U`, `Float_Glide_N` and a sword swing, `Sword_Attack_S1`. All of PauseMenuWait's cases were taken, so
they hang under his fall (case 15, whose leaf has nothing under it), through five bool selectors nothing reaches, on
three of Link's bools the menu's tree only reads in branches that aren't playing then: `WeaponFire` alone swims, with
`WeaponGuardEnhance` glides; `WeaponGuardEnhance` alone treads water, `ShieldEquip` alone climbs, both swing; none is
the plain fall. The patch writes them only while a loop is on, and puts them back once after. Getting there:
- the first switch was `IsAttachedWeapon` ("a loop, not the fall"), but that's also what puts the weapon arms on his
  walk: every loop came with his arms holding a bow, and the loop barely showed;
- the clips sit on leaves nothing reaches with no events (the menu's bow poses), and a menu pose's frame controller
  plays its clip once and holds it: he swam frozen in one pose (his clock stuck at 1.0 in the trace). The leaves lose
  their frame controllers, as his walk has none, and loop;
- the bone blender over his tree (above) takes `Skl_Root` and `Root` from a standing clip, and in the swim clip those
  are what tilt the body flat into the water: he swam upright, arms and face up, over the surface. So the command's
  first node is now the last free bool selector, on `WeaponFire`: swimming and gliding his tree plays without the
  blender. Treading water stays under it (without, its own root bones sank him);
- a first try hung them on an int selector behind his idle that looked free but wasn't: the search for free nodes
  didn't follow bool selectors (their children are `Condition True`/`Condition False`), so his idle reached it, the
  tree had a loop in it, and the "free" clips were his face's blinks. Now the search follows them, and the build stops
  if the new branch could reach back into his tree.

`survey lonk pose <name>` plays a clip where he stands for 5 s. Try `swim`, `fastswim` (preview only),
`tread`, `climb`, `cling`, `climbdown`, `climbleft`, `climbright`, `glide`, `swing`, `bowidle`, `bowwalk`
or `bowair`. `off` ends the preview.

### In the air and on the road

I wait for `ParasailGlide` on your lower body. When he falls after you he picks a side and aims 3.5 m
out, banks up to 12° into a turn and follows your rise or sink up to 6 m/s. He has the glide pose.
There's no canopy yet. His feet take two updates to show a new clip, so I start the landing pose early
but leave the ground contact and foot IK until he actually crosses the floor. In a 5 m test drop with
`survey peek fakeglide` the toe gap at contact went from 1.21 m to 3 cm. The change of pose still
trips a toe alarm. I haven't measured a real updraft or a long turn with you.

On horseback or at a steering stick your trail can go places his feet can't. He follows its projection
onto dry ground, up to 18 m/s, and waits where the route breaks. After half a second back on foot on
dry ground he tries to jog up or, if stranded, reappear behind you. A horse whistle still calls him.
The surface checks need a real ride.

On a clean rising jump I fit gravity from the change in your vertical speed. If it falls in the low
range (5–13 m/s²) he uses that for this jump. Otherwise he keeps 32 m/s². I don't infer gravity from
where you are on the map.

### Shield surfing

In Buddy with a copied shield he watches for `SurfingOn`. Waiting for him to land first cost him
the whole roll. Now he can take it over halfway through a hop, or push off at 7.8 m/s upwards from
the ground. I used 14 `Shield_Board_*` clips for this, from `Temperature`
3056 to 3069. They cover getting on, riding, carving both ways, braking, spinning, jumping,
falling, landing, getting off and hitting a steep face.

The shield still belongs to his equipment link 4. I move its render matrices under his boots and
leave foot IK off so it can't plant a foot through the board. During the roll the line from his
soles to his waist turns the shield all the way round with him. On the ground it banks into turns.
I give a fused part the same change of position and rotation only after checking the owner, shield
and part. Otherwise a nearby sword fuse could go for a ride. I restore the matrices on the way out.

I project gravity (28.5 m/s²) onto the slope from his floor ray and take off `1 + 0.025 × speed²`
each second. He can leave the ground over a crest. He aims a metre ahead and 2.4 m to one side of
you. Within a metre of that lead I leave his speed alone. He speeds up if he falls behind and
brakes if he gets ahead. He coasts through the dismount and carries his speed into the run, up to a sprint.

On clear ground I use `survey lonk surf run` for a short straight ride or `survey lonk surf pose 3056`
for the mount. `survey lonk surf status` reports the clip, speed, gap and matrix writes, including
the fused part. `survey lonk surf off` ends the test.

### Swimming and climbing

Swimming: his floor ray goes through water to the bottom, so the water's surface comes from the game's own
`QueryPhysicsRaycastWaterSurfaceInDownwardFromPosition` (its compute, 0x26f144c, found from its name string through an
ADRP+ADD scan and its vtable): the same raycast as his, with the filter's layer word for collision layer 0x26, the u32
at `[[[[main+0x395dac0]]+0x18]+0x48] + 0x26*4` in the high half and 0x11 in the low (minus the usual 0xfffc bits), and
a hit is water when its layer (`q+0x48`) is 0x26 to 0x2b. I check the depth before picking his stride. A river under a bridge used
to count, so the surface has to reach him too. He starts swimming at 1.65 m depth and stays in until
1.50 m. That gap keeps a small change of depth from switching him back and forth. I leave his feet
alone while he's wet and ease the ground fit back in after two dry samples.

Treading water his feet are 1.4 m under the surface, as yours are. Swimming he's 1.5 m higher, since the swim clip's
own root bones put his body down in the water; the height jumps one frame after the clip switches (the game shows a new
clip one update later), or he snapped between the two. He swims at 2.5 m/s, at your speed when you swim faster (up to
6 m/s, the stroke up to twice as fast), with a surge on each stroke (push 0.35 by default). The new
burst and shore transitions have only had offline tests. He treads water after 3/4 s of stopping and swims
while you swim (beside you he slowed and caught up, flipped between the two, and bobbed up and down). The fast-swim clip is preview only.
Its built-in lunge, with its own root bones, shot him ahead and snapped him back. No emotes in the water (a snack
treading water stood him still, and he stopped following), and a drop ahead doesn't count as blocked (the pond floor
looked like a cliff every way). Out of the water: his ledge jump wins over the swim clip (it only takes off once his
gait is the jump), and he flies till he comes down in the water again (from the jump's top the swim pulled him back,
and on the way up his feet start under the surface). Tested in a pond on the Great Sky Island, with the user watching:
the stroke at your height, treading water, swimming out onto the bank. `survey peek water` lists the ponds within 200 m
(water with a floor under it: at an island's edge there's water with nothing under it, and I fell off the island).

Climbing (reworked, tested with the user climbing beside him): you're climbing (your body plays a `Climb` command), 1 m
above him or more, and there's a wall in front of your chest (or between you) at 1 m and at 1.8 m up: he climbs it,
starting in a hang, 1.5 m to your side and 0.4 m below you. The mod gives him Link's own climbs: a float selector on
`Temperature` (which the patch writes while he climbs) picks up, down, left, the pull-up over the top, the climb jump,
or hanging still; right goes through all three loop bools. They go round the root's bone blender (standing hips put his
hands in the wall and his feet off it) through a free blender whose bone group holds his Root alone. Then the fit: every
frame his hands' and toes' gaps to the wall, read from where the game draws them, move him nearer or further, lean him
in, and turn him so both sides touch (measured 5 to 15 cm off the wall, hanging and moving sideways). He faces the wall
across his whole body (rays 0.35 m to each side), not by one spot of it (carvings pointed it anywhere). Things that
were wrong, all found with the recorder below: his walk kept pulling him back to his spot beside you while he slid
along the wall (the sideways climb played on the spot), and his drawn heading was turned towards you every frame (with
you behind him he flickered left and right). You climb-jump: he follows your measured jump (a short crouch, then 3.9 m
in 0.4 s). Over the top: Link's pull-up clip, then a step in. A clip picked mid-climb would start wherever his command's
clock is (sometimes near its end): another command and back in the same frame starts it from its first frame. You step
off onto a walkable slope partway up: he keeps your height, slides over and steps off where the wall in front is walkable.
He drops only when you're below him and off the wall, or after 15 s without you, and follows you off ledges up to 25 m.
I stopped at six cases here. This was before I found out [why adding a node crashed his spawn](#room-for-more-animations).

On a real cliff I put him on the wall with `testclimb`. He caught it in 0.30 s, moved up, left and
down, hung still and pulled himself up once. He checks for support and headroom over the lip, then
plants his feet for 0.35 s. That test skipped the approach. The turn onto the wall and the fall back
down still set off alarms.

### Drawing a weapon

Standing, he reaches for his weapons like Link. Link's own `Equip_Sword_On_Natural` / `Equip_Sword_Off_Natural` (and the
`Lsword` and `Spear` ones) as an emote. The `UseItem` value `EatCookingDish` (his meal, which now eats like a snack)
goes to a free int selector (an idle branch's weapon cases) on `HoldAnimationType`, which nothing reads during an emote;
21 to 23 draw a sword, two-hander or spear, 24 and 25 put away a two-hander or spear, anything else a sword (1 to 5
would have the menu's AI draw his sword). The clips are six free leaves with no frame controllers. The weapon switches
partway in: 12% into the draw clip (Link's tree has its `WeaponDrawn` event at frame 0, but there the clip starts
further in; at frame 0 I saw the sword jump into his hand before he reached for it) and 15% into the put-away
(Link's `WeaponHold` event is at frame 4 of 14; I found that a bit late). Both are my eye, a few frames
at a time; `survey lonk drawat|putat <0..1>` changes them live. The clip takes about a second: putting away before
it's over cuts into it. If he's braking when you change, he gets half a second to stop. Moving, his weapons still just
switch (my call): the clips are his whole body, so his legs would stop.

Weapons out, he walks and runs like you do with them out: Link's tree lays the weapon's `_Upper` run clip
(`Sword_Move_Run_Upper`, `Lsword_...`, `Spear_...`) over his run's arms. Lonk's walk and run cases go through a bool
selector on `IsAttachedWeapon`, which the patch sets when his weapons are out, then string selectors on `Arrow` (the
menu's only for the bow), which the patch sets to the weapon's kind from its name. All of it is nodes of the menu's
weapon poses he never reaches. He plays that clip as his whole body: laid over his run with a bone blender, the
blender sat under the stand-still blender and the run's drift came back in (tested with the run on both sides of the
blender: still drifting, so it's the nesting, not the clip). The clip's own legs are a little plainer than the run's,
and its own bounce is smaller, so the patch's bounce is a quarter bigger with weapons out.

`survey drop` takes pieces off him. There's no delete call yet, so each one gets view mask 0 (`0x50138c`) and is
moved 50 m underground.

## The "ForSale" crash

Spawned mannequins crashed the game about half a second after Link walked up, before any prompt.

- The player's nearby-interaction search (`0x5e3294`) finds the mannequin's type `0x17` entry and calls
  `0x21368b4` → `0x2136620`.
- That looks up the actor's outgoing link named `"ForSale"` (`0x2136510`) in the actor link graph
  (`[0x3ad74b8]+0x240`, one node per actor at `actor+0x370`). In a shop the mannequin is linked to the item it sells.
- Ours has no link, the lookup returns null, and the incoming-link count at `0x2b05778` reads `null+0xf4`.

The fix reorders the count's first eight instructions so a null node counts zero links, with one `cbz` added and the
loop's branch target kept in place. Real nodes get the same result as before. It's applied only in test mode, after
checking the original words. As a bonus, the mannequin turns into a working shop in the middle of nowhere
("Hylian Tunic, 130 rupees").

## Moving

`forceSetMatrix` (`0x45ce70` in 1.4.3) sets an actor's full transform through its physics component. Every frame
every body piece is set to the same anchor point, turned to face Link (yaw only). That keeps the three pieces one
figure.

Height comes from a physics raycast straight down, set up the way the AI node
`QueryCheckCliffRayCast` (`0x260b30c`) builds one on its stack:

- a 0x178-byte query: vtable `[main+0x395d990]+0x10`, start at `+0x08`, end at `+0x14`, fraction `-1` at `+0x3c`
- a collision filter at `+0x128` (vtable `[main+0x3988178]+0x10`, layers `0xfffcffff00000011`), pointed to by `+0x60`
- `bool 0x1952a4(&query, 0)` casts it and leaves the hit position at `+0x24`. Its cleanup calls are empty.

It hits whatever Link can stand on, sky islands and rocks included (checked against Link himself, dropped on the same
spot: both 1520.99). Where it misses, the game's terrain heightmap (the AI node `QueryTerrainGetGroundHeight`:
`T = [main+0x3add550]`, `scene = 0x2b7332c(T, pos, 1, 0, 300.0)`, then `0x5db4c0(&height, xz, scene, -1, 0, 1, 0)`
answers 1 or 2) was the fallback before he had feet, then Link's own footsteps: a ring of his last 512 positions, one every
25 cm. Letting gravity do it doesn't work, because setting the transform every frame keeps gravity from ever catching up.

He has feet now. The ray starts a step (0.7 m) above them, not above his head: starting from 3 m above the higher of him
and Link, a boulder up to 3 m tall counted as floor, so he stepped onto it, and the next ray started higher still. That's
how he walked up walls and onto cave roofs. Floor lower than his feet and he falls (Link's 32 m/s², down to that floor);
floor too steep (normal y under 0.6) and he doesn't step onto it.

Walking up stairs, easing onto each step by itself made him rise in jerks: 10 cm, then less and less, 7 times a second,
next to your steady 3.6 cm a frame. It looked like he ran at a low frame rate. So while he walks he follows the average
of the floor at five points over 80 cm along his way, and to him a staircase is a ramp. Only where the floor keeps going
one way (stairs, a hill): over a rock, up then down, the average sank his feet into it. A drop of more than half a metre
he still falls down.

The same raycast steers him: before each step he probes 1 m ahead at chest height (anything there is a wall) and at knee height, and if something's there (and it isn't
a walkable slope, judged by the hit normal at `+0x30`) he tries 30, 45, 90 and then 120 degrees to one side, then the
other, starting with whichever side worked last so he doesn't dither. A ledge counts too: no floor within 2.5 m below his
feet 0.8 m ahead. Boxed in, he waits. A stair isn't a wall: when what the knee ray hit has its top a step above his
knee, rising gently from his feet, he walks on. Up steep stairs the ray hit the steps a metre ahead, and he swerved out
and back every few frames.

He also looks before he picks where to go. A wander tries 8 random directions and measures how far each one is really
walkable (the knee-high ray for walls, then a floor ray every metre, following the floor up and down), and goes to the
best one, stopping short of the wall or ledge. More than 15 m from Link, the directions are all roughly towards him. A
flee takes the clearest way near "straight away from Link", and when he gets stuck the sides come first; 25 m off he
stops and watches you, and runs again if you come within 12 m (set as a mood he ran till he was lost, popped back next
to you, and ran again). Tested in the
Temple of Time's hall (walls, pillars, stairs): wanders and flees back to back for 100 s, 99-100% of the frames he
tried to move he got somewhere (`lonk stats` in the log every 10 s).

Stranded for 3 seconds (5 m above or below Link or 30 m away while getting nowhere, 60 m away, stuck against something,
or no floor), he pops back next to Link: behind him, else to a side, else in front, wherever a ray finds flat floor at
Link's height. Up a staircase or off on a run of his own is fine. Following you for 4 s without getting any closer
(pacing along a ledge he can't get over) counts as lost too. The "behind" mood's teleport uses the same spot.
Pacing counts as stuck too: 3 s of heading somewhere still more than 2 m off and ending up within 1.5 m of where he was
(fleeing on a sky island he ran up and down an edge at full speed for 15 s, getting 0.4 m further every second, so the
one-second check never fired). A wander then picks somewhere else and a flee turns.

Walking through Link puts the mannequin's collision above Link's head, which the game reads as a low ceiling, and
forces a crouch. Lonk keeps 1.1 m away and slides around instead, unless that would put him in a wall or off a ledge
(which is how you could shove him through walls). Beside you (buddy) he keeps 1.4 m: running in circles round you, he
cut in to 1.1 and it looked too close.

## Seeing enemies

To pick fights he has to see enemies, and there's no actor list I could find (lotuskit only tracks the "resident" actors,
and scanning the actor manager's memory for his own pointer only found heap noise). Rays turned out to be the way. The
game's AI node `QueryPhysicsRaycastIsHitDynamicActor` (vtable found through its name string: `getName` at `0x26f0760`,
its run method `0x26f0448`) casts the same query as his floor ray and then reads the actor off the hit: the body at
`q+0x170`, its ActorLink at `[body+0x110]+0x18` (through `0x1cf46d4`), and the actor at `[link object+0x40]` while
`[object+0x48]` still matches the link's id (`0x5fe3b0` does it with a reference). The query's 64-bit filter: the high
word is a collision mask (the game takes it from a preset table, `0xb693dc(filter, preset, 1)` writes `filter+0xc`), the
low word says what kinds of bodies count: bit 0 the world, bit 1 characters, bit 4 big invisible volumes.

In my first test he saw a Bokoblin 10.4 m away, put a bomb barrel halfway to it and fled. The same
scan found the shrine gate and you. [Fighting beside you and Medic](#fighting-beside-you-and-medic)
covers how he picks an opponent now.

## Small things

- Gifts: freezing (the player's cold flag), he brings a spicy pepper (`Item_Fruit_I`, the only fruit with `ResistCold`);
  too hot, a hydromelon (`Item_Fruit_F`, `ResistHot`). The flags are bits 39 and 40 of `[[main+0x395ea40]]+0x658`, the
  ones the menu turns into `Temperature`, and `+0x6ec` right next to them is the temperature where you stand (15 degrees
  in the Temple of Time).
- Ledges, following you (stalk, buddy, block, behind, gift): when you're 1.5 to 12 m below him, ledges stop counting as
  walls, so he walks off and the falling code takes him down. When you're 0.6 to 7 m above and within 20 m, and he's been
  blocked for a quarter of a second or hasn't got any closer for three quarters, he jumps, but only right at the foot of the ledge, the wall within 1.2 m his way (I found it first: when
  he paced along a ledge, jumping made him copy the jump, and that got him over): upward speed sqrt(2 g (height +
  0.6 m)), the jump clip, and he keeps heading for you in the air (aiming 0.6 m from you, so he lands beside you, not at
  the foot). The knee-high wall check rises with his feet, so he moves on once he's above the edge. 4 s between tries.
- Stay (new): you whistle, he comes (buddy, as before); whistle again within 5 s of the first (a whistle lasts 2.8 s)
  and he stays where he is, watching you, till you whistle once more. Far away doesn't count as lost while he stays (a
  teleport still brings him). One whistle shows up in two of your slots in the same frame: a second one under 10
  frames later doesn't count. Tested with whistle keys: come, stay (he stayed while I went 15 m away), come. Coming from
  over 6 m away he heads straight for you, not for his spot beside you (that spot swings round as you turn, and so did
  he, copying your turns instead of coming), and doesn't stop to turn with you.
- Fighting beside you started with `survey peek fakeenemy`. He ran up to the dummy and swung on the spot.
  I kept that loop for the dummy. Against a live enemy he uses [his own weapon](#native-melee-and-friendly-fire).
- For a photobomb he checks the view cone, two sightlines and a route into the shot. If he can't read
  the camera he uses your facing. I checked his turn against the live camera with `survey lonk photo`.
  I still need the actual camera and selfie zoom.
- Race (new, weight 12 while your pace is over 5 m/s, never twice in a row): he checks 45 m along your
  facing and sets the finish a metre short of the clear stretch. Under 20 m he calls it off. I track your
  best distance to the finish so a long race can run while you keep gaining ground. He runs
  for it at your speed + 0.6 m/s (at block's overtaking boost, + 2.5, he won every time). He gets within 0.8 m first:
  he hops for joy. You're within 1.5 m of it first, him still 2 m off: he sulks and follows. From the panel (you're
  standing at your mouse) he waits beside you up to 10 s and the race starts when you set off; set as a mood it's one
  race, then he follows you.
- Hide and seek (a mood of its own, weight 10): 24 directions, 6 to 14 m, each walkable in a straight line
  (`path_free`, at least 6 m), with floor at the end within 0.8 m of his height (a spot below a ledge: he won't step
  off, and ran up and down its edge), and hidden: a ray from your eyes (1.6 m up) to his chest there
  hits something at least 0.8 m before it. He runs there and faces you; within 3 m once he's there, you've found him
  (startle, flee; counted from the start, he was found on the spot every time, since he starts right beside you);
  after 25 s he gives up and follows you again (his own 25 s: with the brain off the mood's count is an hour, and he
  hid forever). No closer to his spot for 2 s, he hides somewhere else, three tries.
- A wander, after its emote and a couple of seconds' rest, goes on somewhere else (with the brain off it used to be one
  trip, then standing there for the rest of the hour). He strolls there at his walk (2 m/s), one trip in three at a
  jog: always running there looked like an errand.
- Block: his spot is 2.5 m in front of you, inside the floor there (looked for 4 times a second); with less than about
  1.4 m of floor in front of you (a cliff edge) he stays where he is and watches. At an edge his spot was out over the
  drop and he sprinted back and forth along it. Not in front of you yet, he goes round you, 2.5 m out on his side, then
  in: straight at his spot he ran into your back and sprinted along glued to it. Till he's on his spot he goes your
  speed + 2.5 m/s (at least a sprint), and he only counts as in front 1.5 m ahead (not any more under 0.3): 1 m ahead of
  your sprint he dropped to a sprint, headed in at a slant and stayed level with you, jittering. Stuck for a second (a
  wall), he follows you for 5 s, then tries again (it used to be for the rest of the mood). Before that he got "lost",
  popped behind you, and tried again, every 3 seconds.
- Buddy mode, both standing still for 7 s: now and then he looks up, looks around or snacks.

### Stopping by a fire

He needs to be standing still about two metres from a campfire or cooking pot. I borrow hits from the
enemy scan and cast low rays too, then check the actor's name, identity and position again. He can
crouch and have a bite where he stands. I can't tell whether the fire's lit. I've tested the rest and
the interruption with a stand-in. I still need to measure where real pots and fires sit.

I group the commands in your first four animation slots so one action gets one reaction. Building,
Recall, Ascend, discoveries, cooking, the scope and the map have their own waits and share a 12 s gap.
Heat and cold take three readings. For a view I look for two drops and wait for him to move 5 m before
another. Which commands actually turn up in play still needs checking.

## What he costs

The `lonk stats` line breaks down his step, checks, drawing, dressing, combat, body and recorder. With whole-session
recording on at 30 fps, five quiet 600-step windows in Buddy averaged 0.91 ms per tick before I cut
duplicate probes and reads and 0.90 ms after. The ranges overlap. That's an idle measurement.
On a later run with `obs lite` I got 0.65 ms per tick, 0.22 of it in the recorder.

## Coming back

First thing every frame, even during a load, I read each body piece's name back from the actor
(`actor+0x218`). If I can't read it I forget the piece. I forget `zzLonkActor` as soon as his body loses
its model (`0xba8854` returns 0): on a death or a fast travel the game takes the body apart model and gear first, and the
name only goes much later. In between, his gear code and the twin weapon code kept calling into the dying body; on the
second fast travel in a row the game crashed in `0xcbffa0` (his equipment user) once that memory was reused. Once he's
forgotten, nothing touches him. Lonk respawns two seconds after the player stands somewhere real again (the player
actor that exists on the loading screen sits at the origin, so that doesn't count), whether his brain runs or a single
mood does (with the brain off he used to stay gone: I fast-travelled and lost him). Nothing of the old body
carries over: its animation slot (freed with it), a jump or an emote in progress. Tested by dropping Link from 150 m:
game over, Continue, and he's back, dressed, picking his next mood. Tested: 5 shrine fast travels in a row and a
bomb-barrel death, back every time, no crash.

On a death screen the player still stands where they died, so he respawns there, and the game then puts the player at
the autosave. He used to sprint over from the grave. Now, when the player moves more than 15 m in one frame (a respawn,
a load) and he's more than 10 m away, he pops in behind them, the same way he does when he's lost (`spot_near`).
Tested: "so creepy he spawned behind me, keep it".

## The brain

Every 6 to 12 seconds a weighted dice roll picks a behaviour: stalk 25, buddy, block, behind, wander and gift 15 each,
never two gifts in a row. Buddy walks 1.6 m to one side of Link at Link's own (smoothed) speed, a little ahead once
Link moves. Four times a second he looks from Link for 1.4 m of room on his side; a wall or a drop there and he takes
the other side (he used to swap only after a whole second stuck, and sliding along the wall didn't count, so he kept
trying to get round it), and with no room either side he walks behind. Turn round and he keeps the side he's on and
turns with you; turning on the spot he stays put until you're done (he used to set off in the first frames of the
turn, and halfway round he no longer counted as on your other side, so he walked all the way round you). Behind
follows a step back and sprints like stalk does: when you sprint, or when he's over 8 m behind (it only had a run, and
I left him jogging). Turn round with him within 4 m and in front of you and he startles; once he's been behind your back
for 3 s again, you can catch him again (once per mood meant once in a long behind and never again). A gift spawns an apple
(`Item_Fruit_A`), a fish (`Item_FishGet_A`), a monster part (`Item_Enemy_01`) or a `BarrelBomb` next to Link through the
same spawn call. Then Lonk celebrates for two and a half seconds and flees for four. Set to `gift` with
his brain off he follows you for 20 s between gifts. In the first version of `fight` I had to put a 25 s wait between barrels. Left to himself he'd plant one every 5 s.

What you're doing changes his dice: moving (your speed averaged over a few seconds above 3 m/s) he mostly buddies up or
follows you (wandering off or hiding would only leave him behind); standing still for 10 s he plays more (wander, hide
and seek, gifts, creeping up behind you); freezing or too hot, gifts get a big bonus, since that's when he brings a
pepper or a hydromelon.

## Jumping

Link's own jump is three commands in a row (`Jump`, `Fall`, `Land`), and the Player's AI switches between them. Lonk
has two commands, so the patch does the switching: the take-off clip (`Nml_Wait_Jump`, the `UseItem` command, at rate 1
like in the Player's tree, where it has no frame controller) when he leaves the ground, and `Fall_Loop` (case 5 of
`PauseMenuWait`'s selector) once he's past the top, or after a fifth of a second off a ledge. As its own command the
take-off plays from its first frame (it used to start at the run's loop position under the root's sync, so it was over
in a frame or two and he held its last pose the whole way up). His feet touching the floor is the landing (that frame
used to count as still falling, and the next one went back to the take-off clip for a frame, after every jump).

In the air he follows my rule: he copies the player's take-off once, then keeps the way and speed he took off
with (stopping only at a wall: it used to be the ledge check too, so over any drop he stopped dead mid-air), ignores the player and every other reaction, and only lands when his feet reach a
floor. Jumping off the run used to switch to the running jump clip, which moves forward by itself, and nothing undid
that (jumps had no root compensation): most likely why he snapped back on landing. Every jump uses the standing
take-off now.

## His hair

The ponytail is cloth on the hair piece (`Armor_999_Head`, the same as yours), and the game doesn't simulate its
inertia: each cloth part has `ClothReaction` settings keyed on how fast its owner moves (`ReactionSpeed` 5, 15, 20, each
with its own drag and wind). His hung still. He's placed every frame with `forceSetMatrix` (main `0x69a18c`), and with
flags 0 the game takes that as a teleport and resets his cloth: as far as it knew, he never moved. With flags 1 his hair
moves with him (tested: it works). A real jump of over a metre in a frame (popping back behind you, a respawn) still
goes as a teleport, so his hair doesn't whip across the map with him. (The pause menu's own set-transform, `0x2ba758`,
didn't put him where asked: he stood on a boulder metres away.)

## When you hit him

He used to sprint straight away from you for 3 s. On TotK's terrain that ran him off cliffs and into water, so now
(`LONK_MAD`) he only steps back: after his startle he walks 2.5 m away from you at a brisk 2.8 m/s (the clearest of five
directions near "away", checked for walls and floor; with less than 0.8 m of room he stays put), turns round, and then,
one time in three each: drops something at your feet (a monster part, or one time in five a bomb barrel), eats (and
sometimes pulls the yuck face after), or pulls the yuck face or hops for joy. Then back to his mood.
`survey lonk hit [gift|eat|silly]` sets one off without a sword.

What didn't make it: dubious and rock-hard food (`Item_Cook_O_01`/`02`) never spawned (the request goes through, no
actor comes out; cooked food isn't an actor of its own in the RomFS); squaring up (as twins his weapons are already out
whenever you swing, so drawing them didn't show; a dash and two hops looked goofy, a slow walk-in and stare-down was too
much); looking up, which is a 0.8 s glance and read as nothing.

## Seeing what he does

I can't watch the game, so the patch keeps notes for me. The body log (`survey lonk body`, `bodylog <frames>`) gives both
Links' hands, elbows, feet, knees, waist and head, each against the wall, floor and water, from the game's own bone
matrices (a model's skinning palette, two copies written in turn, the newer one is the one that changed). The recorder
keeps the last 15 s of both Links every frame; `survey lonk mark [note]` or the panel's **Save 15s** writes it out,
with the gaps worked out a little each frame so the game doesn't hitch. Alarms watch for a part inside a wall or the
floor, a foot floating or sliding, a limb or his waist jumping in a frame, a clip not moving, a clip that goes somewhere
while he doesn't, a sudden turn, two of him, or gear in his hand while it's put away; each also marks the recorder.
Your own Link runs the same tests, only counted, to show how touchy each one is.

For a whole session I use [`survey lonk obs lite`](../README.md#recording-a-run). I can still go
through both skeletons a frame at a time. It leaves out the automatic ground scans and the rings of
scene rays. I can ask for one ground scan with `survey lonk scan him`. Use `survey lonk obs on`
for the whole lot or `survey lonk obs off` to drain the queue and stop the writer.

For replay, `survey lonk simrec on` adds [`sim_frame`](../src/lonk_sim.h) records to the same
`.obs` file (`OBS_REC_SIM = 11`). I can match the floor readings, weapons, up to eight enemies
and six arrows to the two Links by layout and frame number. Starting with `TOTK_LONK_OBS=1`
turns this on too. `survey lonk simrec off` leaves the rest of the recording alone.

### Sneaking through low openings

The body command is `Crouch` or `CrouchMove`. The low hop is `FrontRoll`. Its ground point stays on the floor while the feet lift inside the animation. Case 14 now reuses the menu's Lift selector on Temperature. Values 3000–3003 select the crouched idle, walk, run and forward step. The celebration remains the default. Rebuild the RomFS mod together with the patch.

The standing root keeps the clip from moving him twice. It also removes the squat's change in height, so the runtime measures waist to toe distance before foot IK, lowers the drawn body and adds a short rise during the hop. The ground point still drives steering.

When a ceiling ray hits above a crouching player, he aims for recent footsteps in order. He keeps the bends, checks the floor along the middle and both edges and checks his own clearance before standing again. Sneaking suppresses the decision to join a fight. The lower wall probes still check for solid obstacles and ledges. This follows a recent route and can miss a tight turn or a moving obstacle.

### Lock-on movement

While following nearby, he watches for LockOnWait, LockOnMove and LockOnTurn. A short ray along your facing checks for an enemy. He can also use a recent sighting near that line. This estimates your target, so groups and changes in elevation can fool him. Without a match he faces your way. He picks a stride from his own movement relative to that facing and holds changes for 50 ms to filter small corrections.

SideStep covers both forward jumps and side hops. The first movement after the command distinguishes them. A side hop can curve as you circle an enemy. BackFlip has a separate take-off and landing. The flip bypasses the standing root so he can rotate, with a height correction to avoid adding the animation's rise to the jump twice. He still checks headroom and walls.

Rebuild the mod alongside the runtime. Case 14 uses Temperature values 3004–3013 for the stance, four strides, two side hops, flip, landing and forward hop. The forward hop keeps its own lock-on animation through the descent.

With the shield drawn, case 16 layers Shield_Guard_Wait on the left arm. With a sword too, case 17 uses Sword_Guard_Wait on both arms. The same stride selector drives the legs in both cases. Both guard masks take Root and Skl_Root from the stationary guard clip. The runtime bypasses the usual standing blend for these cases because nesting the two blends let his body move a second time and snap back at every loop. Backward and sideways strides are shorter, so their clocks run faster at the same ground speed. The flip and its landing keep their full-body poses. These poses don't intercept attacks.

### One-handed and two-handed attacks

The runtime mirrors your melee attack commands (`CutS1`..`CutS4`, `CutSF`, `CutDash`, `CutJumpSt`/`CutJumpEd`, `ChargeWait`, `ChargeAttack`, `ChargeLSwordSpin`) through Temperature cases `3014`–`3044` and `HoldAnimationType` cases `18`–`20`. Blunt weapons read your `WeaponBlunt` flag and route to their own swing clips.

- **One-handed combos & finishers:** Wind-ups (`Sword_Charge*`) bridge short `ChargeWait` gaps between swings. Cuts reset cleanly via the Lift selector so rapid swings don't get smoothed away by a 10-frame fade. The finisher and jump-attack landing bypass the standing root so his full-body spin and crouch land cleanly, with a single upward impulse matching your `CutJumpSt` rise.
- **One-handed charged spins:** Stationary spins use an `ArmR` root-only blend so his waist doesn't drift across the ground while turning; walking while charging layers the charge torso mask over four directional strides (cases 18–19).
- **Two-handed attacks:** Heavy swings, spins, dash cuts and jump slams use case 20, taking only `Root` from standing so hips stay active without doubling spin rotation or lurching forward on slams.

With a spear I look at the weapon he's holding. A horn on the end can fool you if you go by
the fuse. He puts his shield away and gets two thrusts and a finisher, a dash, a jump attack
and a rush if you hold the charge. I let the 30-frame wind-up finish before looping the hold.
The spear squat at `3072` has no frames, so I kept the crouch he already had.

### Trails, sparks and sound

I kept the game's original effects and added six direct calls to the `PauseMenuPlayer` ELink user.
[make_mod.py](../mod/make_mod.py) adds `SwordBlurRef`, `EffectBlur` and the spine parameters to his
actor pack and raises the resource size entries for the enlarged data.

The white trail starts on his own weapon. A charged sword spin uses the full circle, left or right.
For a heavy slam or landing I cast down and turn the ring, dust and flash to fit the ground. They
can't do damage. In one heavy release the blade tip went from 1.69 m above his feet to 2 mm in one
frame. That's where I put the impact. `survey lonk vfx` reports the active slots, gait and clip clock.

For a dragon part on his blade, `survey lonk vfx elemental on` lets me try the game's fire, ice or
electric effect. I check the weapon's active element and look for an effect already playing on the
part before starting one. I still want to check for doubles in play, so it starts off. Use
`survey lonk vfx elemental off` to switch it back.

For sound I ask the game's SLink2 users for swing, bow and voice cues. I give the bow a callback to
play its own draw first and wait for a confirmed shot before release. Eating already had sound.

I added ten calls to `PauseMenuPlayer`, taking it from 650 to 660. The Player bank covers starting
to swim, answering your whistle, the scrape of the shield and a surf jump. I've seen the scrape
start and stop in play. I use `M_Col_Static` for melee and arrow blocks and the three landing
sounds (metal, wood and stone). For the `GuardJust` parry chime (650), I reuse the same
`Guard_Metal_Metal_00` clang as a normal block (651) at 1.36× pitch and full volume.
Both are on by default. If they land on the same frame, the parry wins.

I check the owner and generation before moving or stopping a sound. `survey lonk sfx on|off|status`
controls these extra cues (on by default). In the [floating HUD](../README.md#floating-hud) they're
under **Style & more → Poses & options**. I've counted starts and stops. The mix still needs a listen.

### Bows, arrows and fused materials

Bow mirroring uses `HoldAnimationType` cases `27`–`33` layered over ground strides (and `Fall_Loop` + bow arms in mid-air), with dedicated `A_Pose_Bow_Wait` at rest so his feet stay planted when carrying an undrawn bow. Aim pitch comes from your wrist line via bounded lean, and walking aim restores step rise and sway from relative ankle heights.

The inventory shooter has one `NormalArrow`. In Lonk's own `ShooterParam` I raise both
`CreateNumOnInitialization` and `MaxActors` to six. He nocks one, brings it into the world along his
wrist line and fires when your shooter counter advances, copying the shot's speed, power and flight
parameters. I check the line past you first. You can pick up landed arrows. When all six slots fill
I return the oldest landed arrow through `0x1bfa7a8`. Cancelling a draw returns the nocked one too.

I read the part on your arrow from `Shootable` and only copy two physical materials. Explosive,
elemental and homing fuses stay on your arrow alone. For an allowed part I spawn a separate copy
and attach it through `0x1d1ee5c`. Changing your mind mid-draw changes or clears his part without
spending anything from your pouch. Shots he decides to take himself are always plain.

In mid-air a blank aim slot can last 100 ms. I let the pose bridge that gap and two release frames.
The actual shot still follows the shooter counter. A throw makes him turn to watch. Long slow-motion
draws and the different kinds of throw need more play.

## Native melee and friendly fire

I was looking for an attack sensor on `PouchPlayer`. His sword already had one. The sword's a separate actor,
and its `Atk` rigid body stays disabled even when the blade goes right through a Bokoblin.

For the part of each cut that can hit, I take the weapon from his own equipment link 0, check that it isn't yours
and check that its attack layer is 9. I run the game's `Weapon` and `SensorHit` calls (`0x1b68da4`, `0x1bf327c`)
to get an attack id and power, clear the disable bit (`rb+0x68`, bit 11) through `0x3cd100` and put the body
where the blade is (`0x25a450`). I have to keep it awake (`0x283560`). Otherwise he can miss on the first
physics step and sleep through the rest of the swing.

- On layer 9 he hits enemies. In one recording a Moblin went from 58 to 54 while you were doing a backflip.
- Layer 14 includes `PlayerTgt`. The same swing can hurt you, hit your shield (`GuardFailHit`) or get parried
  (`GuardJust`). A contact in the first 0.24 s of your `GuardJust` interrupts him even if my blade check missed
  the shield. I never have to write your life or call the damage routine myself.

I keep the same attack id through the sweep against monsters and in a duel with friendly fire on.
The first thing the blade touches can take no damage at all, with a monster or your shield still to come.
I stop the sensor and restore its layer and disable bit when the window closes, he changes weapon or mood,
you change friendly fire, or 30 frames go by. If his copy of your weapon goes missing, two failed checks of
his link get him another one. I keep checking even if it broke on the last kill and the fight is over.

`survey lonk ff auto` switches to 14 in `duel` only. `on` and `off` override that in every mood. Arrows have
their own sensor. I spent a while watching him draw a bow that couldn't hurt you because I'd asked for `Weapon`
(0) on an arrow. It's `Bullet` (18). With friendly fire on he can start a draw against you at 6–35 m in a duel.
It's a plain arrow from his pool, on layer 14 in flight. On exit or `ff off` I put it back on 9 and retire it.
I've seen one hit you at about 13 m. I haven't checked the far end in play.

The other way round I still have to do the measurements. `PouchPlayer` has no `Player_Tgt_Body` capsule.
I test the path your blade or arrow travelled since the last frame against his shield first, then his body.
A normal or fused arrow that hits either goes back through `0x1bfa7a8`. Three quick blocks break his guard.
Hold a charge long enough and he can read the release and parry it himself (`Sword_Guard_Just`).

Sharing a duplicate face event at node 342 freed 343–347 for the two blocks,
parry, hurt and guard break (case 20, `Temperature` 3051–3055). Flurry Rush still doesn't start. The game's
`ExecuteRequestJustAvoidPermission` (`0x24312b0`) looks up `[[actor+0x228]+0x268]`. On him that's null.

## ZL lock-on, only in a duel

Link has an `AttentionReceiver`. The inventory Link has no sender. One sender gave him a Check
prompt. `Enemy_Drake_Attention` has just `LockOn` and `AttackTarget`, with no model or fight of its own.
I spawn one through the regular `PreActor` path and move it with his chest, 1.15 m above his feet, jumps included.
The game picks the target and lets go of it. You can still switch to a Bokoblin.

On leaving the duel I ask the game to delete the target (`0x63baa8`). I check the links both ways and the
instance id before using it again. I saw the next target get both of the old one's addresses.

That got me a reticle and a camera for fighting a giant. The tag row on the sender includes
`Camera_LockOn_GiantSize`. I give just that `PreActor` a private 0xd8-byte copy of its descriptor with the
tag index at `+0xd0` set to −1. The shared row stays as it was. In the recordings the median distance from
the camera to Link's feet went from 11.09 m to 5.91 m.

Once I got the distance down I caught a frame with Link looking straight at Lonk and the camera 179° round
the wrong side. While `ExecutePlayerCameraLockOn` has our target in its `ActorLink` I give it a private copy
of `PlayerCameraParamLockOn` too. I ease the allowed yaw either side of the target line from 180° to 60°,
and give the camera another 10% of room (near and far boom lengths 5.3/7.3 m to 5.83/8.03 m). Those are
limits on the boom. The distance to his feet varies. Let go of ZL or switch targets and the original pointer
goes straight back. I leave the camera transform to the game.

## Fighting beside you and Medic

In **Buddy** he stays close and joins in. Give him `survey lonk fight` and he'll go looking for
monsters on his own. Between sightings he follows you, still in **Fight**. A kill doesn't end the
hunt. Pick **Duel** or **Nemesis** and he's after you instead.

Every quarter second on the ground he casts rays round both of you. He breaks off if either he
or his opponent gets too far from you.

| Mode | Around Lonk | Around you | Chase limit |
|---|---|---|---|
| Buddy or Spar | 16 rays to 18 m | 4 rays to 8 m | 24 m |
| Fight | 24 rays to 32 m | 4 rays to 14 m | 54 m |

When you're aiming or attacking, seven more go 34 m along your facing at different slopes. He keeps
up to eight sightings. I check the actor, instance ID and life before using one. I match 44 boss
and large-enemy names in 1.4.3, ignoring loose parts and the `Enemy_Drake_Attention` I made for
duels. Otherwise he'd try to fight his own reticle.

He favours wounded enemies. Normally a change of target takes two scans. He can switch straight away if he loses sight of his
target, kills it or has to get a monster off you. Take a hit and a threat within 5 m gets priority.
With your weapon drawn he watches for one closing within 4 m. Sneaking keeps him out of it.

He used to spend 2.6 s circling a Bokoblin the way he circles you. Now he sprints in from beyond
4 m. Once he's facing the right way and in reach, 0.12 s of approach and 0.36 s of wind-up can
put him into his first cut in 0.48 s. He leaves a 0.16 s opening after a burst. He mixes dash cuts,
combos and jump attacks even with a two-hander. If the enemy has four points of life or less he skips the wind-up.

Two close fighters within 2.8 m can get a charged 360° spin. If they get on opposite sides of him
he tries to work round the outside. When rushed he can dodge or brace behind his shield and come
straight back with a counter. He'll close on a reachable ground target out to 15 m. For a flyer he
looks for a bow shot right away. He needs a clear line past you and a ray back to the same opponent.
Those plain arrows use layer 9 and his equipped bow's base attack. In a duel I keep the power at 1.

I use **Wave ×3** in the [floating HUD](../README.md#floating-hud) to give him three opponents.
The survey has one spawn slot, so the panel watches the log for each arrival before sending the next
request. In one fight he got all three killing blows and left dinner 64 cm from you. He waits for
two clear scans before he can cheer, longer for a boss. An empty patch of ground still can't tell
me whether a whole boss fight is over.

I used to count a hit if a monster stood close to him for long enough. A Bokoblin could hurt him
just by standing there. Now I read the active `SensorHit` on the monster and on its weapons. I
check where the weapon swept between frames and remember the monster and attack IDs so one swing
only counts once. For an arrow I follow it out of the monster's shooter and test the bit it flew
this frame against his shield and body.

The wind-up gives him a chance to raise his shield or hop clear. Catch a melee hit in the first
0.22 s of a brace and he can parry and hit back. A heavy blow or three quick blocks can break
his guard. A hit that gets through comes off the life I keep for him. At a quarter left he can
break off to eat an apple. On your side he can do that as often as he needs to.

**Medic** watches your life. A hit leaving you alive on four hearts or less gives him 10 s to get
within 2.4 m of you and less than 1.8 m above or below you. I tried cooked dishes first. Without
the recipe data they had no healing value of their own. Eight roasts, including fish, did.

- With 7–16 quarter-hearts left he picks one of four meals worth 2¼ or 3 hearts.
- With 1–6 left he picks from the other four, worth 4½ or 6 hearts.

He checks four spots by your feet for flat, dry ground and a little room downhill. On a gentle
slope he used to go back and forth between helping and fighting. Now he sticks with the delivery.
The 45 s wait starts only when the game accepts the spawn request. You pick it up and eat it yourself.
Recover above four hearts and he calls it off. He won't do it in `stay`, while he's mad at you,
during a rivalry or with friendly fire on.

## How a duel ends

In a duel he circles about 3 m out. Letting him chase you through a spin took him 4.64 m in one
recording. Now the first two cuts step 19 and 10 cm and he plants for the spin. He decides once
whether to finish a heavy combo. If a locked side hop or backflip takes you clear of a blade that
would have hit where you stood, he leaves a 0.75 s opening. I still need a clean dodge in play.
The clock keeps running at normal speed.

I give him as much life as you have when you start, in quarter-hearts. An arrow costs him two and an ordinary
cut four. A finisher, charge, jump cut or melee guard break costs him six. At 10% or less **and still alive**, he backs
off to 7 m or gives up trying after 2.5 s. Once grounded he spends one of his two apples, plays `UseItem`
with `EatFood` and 1.6 s later he's back to full. Neither apple comes out of your pouch.

Zero ends it straight away. He sulks for 2.5 s and tries to drop you a real apple. If the spawn slot stays
busy you can miss out. If your life hits zero during the fight he gets 1.25 s to look up, provided the scene
lasts that long. All I know is that you died. A fall counts too.

### Picking a fight with him

The first swing can still get the prank. I save his mood, brain and clothes before it. Swing at him again within
4 s, facing him less than 3 m away with no enemy in sight, and he changes into the Yiga set, startles for
0.9 s and fights you. I count changes of attack command at least a quarter of a second apart so the same cut
in two animation slots counts once. `survey lonk hit` just asks for the prank. **Auto friendly fire comes
on in the duel even if you started it by accident.**

### Nemesis

You have to ask for this one. `survey lonk nemesis on` gives him up to 6 s to hide. If he can find a place
to shoot from he gets up to 2 s to line up one opening shot, with a bow, friendly fire and a clear line to
you. Otherwise he tries to come round behind you for up to 3 s. After two moves or 18 s he gives it a rest.
If you're still within 20 m after 30 s he tries once more, with whatever life and apples he has left.
Seeing an enemy ends the hunt.

Whistle to break it off. A rivalry also times out at 90 s, after 3 s over 35 m apart or after 4 s in the
air, swimming or climbing. Losing either actor or warping away cancels it. I stop the attacks, let go of
the ZL target and restore his previous behaviour and look (twins, an outfit or his own clothes).
I don't keep individual slot edits. Give him 10 s before a rematch.

I still want to see the whole sequence in play, from the second swing to the apple, and try the
opening bow shot with someone ready to dodge.

## How the runtime builds

I split the runtime up where I go looking for things. Both the app and the hot-reload plugin still compile
one C file, `games/totk/runtime/world_survey.c`. It includes these in order from [src](../src/).

| File | What's in it |
|---|---|
| `state.c` | Shared state, startup, actor creation and the trail of your footsteps |
| `physics.c` | Calls into the game, raycasts and actor lookups |
| `body.c` | Bones, feet, pose measurements and input probes |
| `animation.c` | Animation slots, moods, dives and inspection commands |
| `gear.c` | Keeping him in the world, dressing him, weapon links and draws |
| `combat.c` | Arrows, fuses, enemy sightings, melee sensors and shield contacts |
| `step.c` | `lonk_step`, including the decisions, fight timing, Medic and movement each frame |
| `recorder.c` | Capturing frames, marks and alarms |
| `survey.c` | Commands, ZL target and camera, frame dispatch and plugin reload |

That's a unity build. A `static` helper in an earlier file is visible to the ones below it. Compile the
entry point once. `KEEP` puts a variable in `__DATA,__lonk_keep`. With `KEEP_REG` I give the loader
its name, address and exact size. Guessing the size from the next symbol used to count the padding
too. I still use the symbols for older builds. An ordinary static starts over.

The host takes a read lock for a command, a tick or a cancel. I work out which variables match
before taking the write lock. Once those calls have finished I copy the state and switch the entry
points under that same lock. A command can no longer change his mood halfway through the copy.

Keep the declarations in order. Touch `world_survey.c` after changing an included file
for an incremental app build. Make doesn't see those changes. The plugin script recompiles it every time.
