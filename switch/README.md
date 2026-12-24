# Lonk ExeFS modules

Choose one profile for TOTK 1.4.3 (`0100F2C0115B6000`). Use a copied save profile.
For PC gameplay, follow the [installation and HUD guide](../README.md#trying-it).

| Profile | Purpose | Live verification |
| --- | --- | --- |
| `canary` | Loader and build checks, no hook | Windows |
| `observe` | Read-only probe at `0x2dab68` with memory queries | Pending |
| `observe-2dabb8` | Alternate read-only probe at `0x2dabb8` with memory queries | Pending |
| `observe-recomp` | Read-only probe at `0x2dab68` with startup bounds | Windows |
| `observe-2dabb8-recomp` | Read-only probe at `0x2dabb8` with startup bounds | Windows |
| `follow-recomp` | Auto-spawn and follow at `0x2dabb8`, no chords or HUD commands | Windows |
| `full-recomp` | Full companion AI at `0x2dabb8`, mode chords and HUD commands | Windows |

Windows results are from native `totk-pc-recomp v0.5.4`, including the SD command bridge
and `LonkPanel.exe`. Modded Switch hardware and emulators remain unverified.
The canary and observers need only ExeFS. Both active profiles write game state and
require the eight-file standalone RomFS.

## Windows command bridge

Only `full-recomp` calls `nn::fs::MountSdCard("sd")`. It mounts lazily from the gameplay
hook because the recomp loader cannot resolve host filesystem calls during `DT_INIT`.
After mounting, it skips existing commands and reads new lines from
`sd:/lonk/commands.txt` every ten ticks. The Windows HUD writes to the matching
`profile/sdcard/lonk/commands.txt` and reads `logs/totk.log` under the game directory.

[`verify_module.py`](tests/verify_module.py) requires exactly five `HOST_FS` imports
from `nn::fs` for this profile, each with one `R_AARCH64_JUMP_SLOT` relocation.
They are `MountSdCard`, `OpenFile`, `GetFileSize`, `ReadFile` and `CloseFile`.
All six other profiles require zero dynamic imports and no `DT_JMPREL`.

## Build and test

From this directory with Clang, Git, Python 3, liblz4 and Docker installed, run
the following commands. Each build replaces `subsdk9`, `main.npdm` and
`lonk_exefs_manifest.json` under `out/exefs/`. Keep the manifest with the
build for packaging. It records the compiled profile, title and v1.4.3
build ID plus each binary's byte count and SHA-256 digest.

```sh
make test
# For PC gameplay
LONK_PROFILE=full-recomp ./build_docker.sh
# For diagnostics on a new host
LONK_PROFILE=canary ./build_docker.sh
# After a successful live canary, build the default observer.
LONK_PROFILE=observe ./build_docker.sh
# Build a recomp observer with the local devkitA64 toolchain.
make EXLAUNCH_DIR=../exlaunch LONK_PROFILE=observe-recomp
```

The script checks out pinned exlaunch and builds offline in a pinned
devkitA64 container. For local devkitA64, libnx and switch-tools with
the same upstream revision and liblz4, use `make EXLAUNCH_DIR=../exlaunch`.
See the [SDK compatibility notes](patches/README.md) and
[GPLv2 distribution notice](LICENSE-EXLAUNCH.md). CI builds all seven profiles. The Docker
wrapper builds one selected profile per invocation.
The verifier compares raw or LZ4-decoded segments to the linked ELF,
checks the 256 KiB NSO BSS limit and requires `DT_INIT` to point to
`exl_module_init`. It also checks the linked AArch64 text for forbidden
thread SVCs and checks the recomp probe and its callbacks against the
allowed SVC list.
Only a manual workflow run uploads binaries with corresponding source.

## Diagnostic test sequence

Use an unused `subsdk9` slot. Put `subsdk9` and `main.npdm` together in
the emulator mod's `exefs/` or in
`atmosphere/contents/0100F2C0115B6000/exefs/` on a copied profile.
Keep the originals and avoid overlapping ExeFS or instruction patches.
Remove the pair together to disable the probe. No RomFS assets are required.

1. **canary** checks the complete main mapping, unique GNU build ID
   `277178b7dba1b6d4949a84778d4abc58b31b34f5`, text end `0x2bb9c00`,
   image end `0x3adf000` and four instructions at `main+0x2dab68`.
   Look for RX and R, then contiguous RW mappings and `LONK_CANARY_OK`.
   RELRO can be absent, partial or full at startup. Protected pages may
   appear separately or merged into R. Confirm startup reaches the title screen.
2. **observe** requires the same checks and guest validation. Look for
   `LONK_OBSERVE_OK`, then samples on the first callback, transitions and
   every 120 callbacks. Compare thread changes, callback
   intervals (`min_ns`, `max_ns`, `last_ns`),
   dropped callbacks, player slot clock deltas, scene, world generation,
   ready/held/rejected totals, SVC queries, cache hits/misses and zero
   writes through loading, menus and play. The counter measures callbacks.
   Its relationship to presented frames must be measured. Check
   `ready_to_held` and `held_to_ready` when opening and closing menus.
   `ready_same_ptr_cycles` counts complete ready → held → ready cycles
   with unchanged scene, player and world generation and no rejected reads
   of the guest snapshot. Other stalls can also cause these transitions.
3. **observe-2dabb8** is an optional timing comparison with its own
   four-word signature and BL relocation test. It replaces the default
   site. There is no arbitrary-offset build option.
4. **observe-recomp** (`0x2dab68`) and **observe-2dabb8-recomp** (`0x2dabb8`)
   target `totk-pc-recomp` after the same canary. With `LONK_MEM_BOUNDS_ONLY=1`,
   startup records main, alias, heap, stack, module data and the live
   thread stack. Missing bounds disable installation. Check for
   `Lonk registered bounds=` and `svc_calls=0` during observation. These
   static ranges cannot detect unmapped pages inside a reservation.
   Use the regular observers on Switch and emulators for per-tick
   `svcQueryMemory` checks.

All observers use the `tpidrro_el0` thread-local pointer as the thread
identity in logs. A zero value drops the callback and resets the pad edge.
The observer reads the game-consumed default Player pad. It skips custom
routes, changing identities and unreadable selectors. For the common
FullKey, Handheld and JoyDual conversion, Plus emits both bits of `0x00c00`
and Minus both bits of `0x01200`. A partial pair is ignored. The L+R+Up
edge count is telemetry only. A thread change clears the armed edge.
Release the chord and D-pad to rearm.
Single Joy-Con conversion has not been validated. Memory queries cannot
pin mappings against concurrent unmaps.

The unsigned NPDM preserves the stock 49 services, FS mask, save owner,
stack and system resource size. The canary retains stock kernel capabilities.
All hooked profiles add only session creation, reply/receive and process map/unmap
for exlaunch's temporary page aliases. The host-only INI parser is tested
separately and omitted from all profiles.
