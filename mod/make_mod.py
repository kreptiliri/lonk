#!/usr/bin/env python3
"""Build Lonk's companion actor and animations from your own v143 RomFS.

The companion has a private copy of the inventory actor, shooter and animation tree.
The stock menu keeps its original resources. Both actors use PauseMenuPlayer's
extended ELink and SLink tables. Use an empty output directory.

usage: make_mod.py <MacNativeGames checkout> <extracted/v143/romfs folder> <dt-12345/asb checkout> <output mod folder>
       make_mod.py <romfs> <v143-main> <MacNativeGames checkout> <out>
       make_mod.py --standalone <romfs> <out>
The main executable is unused. Standalone accepts loose files or an indexed dump.
Install zstandard (0.25.0 for reproducible compression). The ASB checkout also needs mmh3.
"""
import hashlib
import json
import struct
import subprocess
import sys
import zlib
from pathlib import Path
from tempfile import TemporaryDirectory
from uuid import UUID, uuid5

ASB = 'AS/PouchPlayer.root.asb.zs'
ALIAS = 'zzLonkActor'
PACK = 'Pack/Actor/PouchPlayer.pack.zs'
BAEV = 'AnimationEvent/AsNode/PouchPlayer.root.baev.zs'
ACTOR = 'Actor/PouchPlayer.engine__actor__ActorParam.bgyml'
SHOOTER = 'Component/ShooterParam/PouchPlayer.game__component__ShooterParam.bgyml'
ELINK = 'ELink2/elink2.Product.140.belnk.zs'
SLINK = 'SLink2/slink2.Product.140.bslnk.zs'
SIZES = 'System/Resource/ResourceSizeTable.Product.143.Nin_NX_NVN.rsizetable.zs'
ACTOR_INFO = 'RSDB/ActorInfo.Product.143.rstbl.byml.zs'
GAME_INFO = 'RSDB/GameActorInfo.Product.143.rstbl.byml.zs'


def alias(path):
    return path.replace('PouchPlayer', ALIAS)


def align32(size):
    return (size + 31) & ~31


ROOT = 205   # PauseMenuWait's first node: the HoldAnimationType selector
# HoldAnimationType -> (the weapon-equip clip whose node gets reused, what it plays now). Only reachable from the root's
# cases 1 to 5, never from the plain idle.
CASES = {1: ('PauseMenu_Equip_Sword', 'Nml_Move_Walk'), 2: ('PauseMenu_Equip_Lsword', 'Nml_Move_Run'), 3: ('PauseMenu_Equip_Spear', 'Nml_Move_Dash'),
         4: ('PauseMenu_Equip_SwordNoShield', 'Demo_Get_Cooking_VeryGood'), 5: ('PauseMenu_Equip_Shield', 'Fall_Loop')}
# The UseItem command's tree: a selector on the blackboard string "UseItem", which the menu's AI never writes, so the patch
# picks his emote with it. Three of its eating clips stay (one-handed, a meal, a bad one), and five get renamed (the drink
# became his startle) (UseItem value -> what it plays now).
USE_ITEM = 202
# The menu's AI reads HoldAnimationType as the weapon type he holds and draws his sword for 1 to 5: his walk and run had
# his sword and shield in his hands. So his clips sit at 11 to 15, which the menu doesn't know (the patch adds the 10).
CASE_SHIFT = 10
# The run and sprint clips carry him forward by themselves (their top bone, Skl_Root, travels about 3 m a stride), while
# the patch places him by code: undoing that drift at every stop and switch never quite matched the game's own blend, and
# he snapped. So his whole PauseMenuWait goes through a bone blender that takes Skl_Root from a standing clip and the rest
# from his tree, the way Link's own tree uses its Skl_Root bone group (Skl_Root and Root: the drift is in Root). Node 340 is the one free blender (an unused bow
# pose, [arms' clip, body's clip]); its group becomes Lift (only for carrying things), weighted on Skl_Root and Root
# alone (Skl_Root alone left the drift in).
STILL = 340
# The same over his emotes and his take-off (the UseItem command): the take-off clip lifts Root like a real jump, on top
# of the patch's own jump physics, so he went up twice as high. Node 229 is a blender only reachable from an idle
# branch's weapon cases 2 and 3, which the idle never sees (2 and 3 are his run and sprint, straight from the root).
STILL_EMOTES = 229
# Weapons out, his walk and run carry them: the weapon's "_Upper" run clip, which Link's tree lays over his run's arms.
# Lonk plays it as his whole body: laid over his run with a bone blender (on the arm group), the blender sat under 340 and
# his run's drift came back in (even with the run on both sides of it); the clip's own legs are a bit plainer than the
# run's. Each moving case goes through a bool selector on IsAttachedWeapon (the patch sets it: his weapons out), then
# string selectors on "Arrow" (the patch sets the weapon's kind): "Lsword", or else "Spear", or else the sword. All nodes
# of the menu's weapon poses he never reaches. (case: (bool selector, [kind selector, kind selector]))
UPPER = {'Sword': (363, 'Sword_Move_Run_Upper'), 'Lsword': (364, 'Lsword_Move_Run_Upper'), 'Spear': (366, 'Spear_Move_Run_Upper')}
ARMED = {11: (223, [220, 259]), 12: (226, [230, 290])}
USES = {'EatCookingSkewer': 'DemoLookAround', 'EatTooHard': 'Nml_Wait_Jump', 'Drink': 'Demo_Surprise',
        'UseFairy': 'Demo_Get_Cooking_Bad', 'UseEnergyMaterial': 'DemoLookUp'}
# Drawing and putting away his weapons: Link's own clips (his hand reaching over his shoulder), played as an emote (so
# only when he stands: the clips are whole-body for him). UseItem "EatCookingDish" (his meal: the patch eats with the
# plain clip now) goes to an int selector on HoldAnimationType, which nothing reads during an emote. Values 21 to 25 pick
# the clip (at 1 to 5 the menu's AI draws his sword), anything else is putting a sword away. The selector is a free one
# (an idle branch's weapon cases), the clips six free leaves with no frame controllers (bow and sword tired poses).
EQUIP_USE, EQUIP = 'EatCookingDish', 239
EQUIP_CLIPS = [(21, 321, 'Equip_Sword_On_Natural'), (22, 322, 'Equip_Lsword_On_Natural'), (23, 324, 'Equip_Spear_On_Natural'),
               (24, 325, 'Equip_Lsword_Off_Natural'), (25, 333, 'Equip_Spear_Off_Natural'), (None, 334, 'Equip_Sword_Off_Natural')]
# Swimming, climbing and gliding: whole-body loops under his fall (HoldAnimationType 15, so the root's bone blender keeps
# them in place too), picked by three bools the patch writes while one is on (all three off is the fall): WeaponGuardEnhance,
# ShieldEquip and WeaponFire. (IsAttachedWeapon was the "a loop, not the fall" switch at first, but it's also what puts the
# weapon arms on his walk: every loop came with his arms holding a bow, and the loop barely showed, seen.) Four bool selectors nothing reaches and four free
# clips (no events, no frame controls but a plain loop: the menu's bow poses, as it happens). A first try hung them on
# an int selector behind his idle, which wasn't free: the idle reaches it (through bool selectors, which the search
# didn't follow), so his tree had a loop in it, and the clips it took were his face's blinks.
LOOP_BOOLS = ('WeaponGuardEnhance', 'ShieldEquip', 'WeaponFire')
# fire alone: swim; fire and guard: glide (those two lie flat: they skip the bone blender, below); guard alone: tread
# water; shield alone: climb; guard and shield: a sword swing, fighting beside you; all three: climbing right.
# Climbing goes on to a float selector on Temperature (a free one: the menu's weapon poses had it), which the patch
# writes while he climbs: 1001 up, 1002 down, 1003 left, anything else hanging still (the game writes the real
# temperature every frame, before the patch: off the wall it's back by itself). One climb clip, frozen to wait and
# played forwards going down, hung him with a foot in the air and climbed him up while he went down (seen)
CLIMB_PICK, CLIMB_TEMPS = 335, (1001.0, 1002.0, 1003.0)
# (and 1004: over the top, Link's own pull-up onto the ledge, a fifth case added to the selector; he snapped from his
# climb up straight to standing, measured)
CLIMB_EDGE = 1004.0
# (and 1005: a climb jump, Link's own, with you: he climbed on at 1.2 m/s and was 4 m behind, measured)
CLIMB_JUMP = 1005.0
# A seventh case crashed on spawn with the original ASB resource budget.
# (climbing right, with all three bools, skips the root's bone blender like swimming: a free blender of the menu's arm
# poses, set up as that one, holds it in place too; without, he snapped each time it came on or off, seen)
RIGHT_STILL = 221
# And climbing holds only his Root bone in place, not his hips: the root's blender (Root and Skl_Root from the standing
# clip) kept the standing hips, and his hands went into the wall and his feet hung off it (measured: hands 7 cm in, a
# toe 57 cm off); with nothing held, the climb's own Root carried him 0.6 m up each loop and snapped back (measured).
# The patch climbs on the root's way round its blender (WeaponFire on), through a free blender of the menu's, with the
# ArmR bone group turned into Root alone (its one other user, the right arm of the menu's hot and cold idle, loses it)
CLIMB_STILL, CLIMB_GROUP = 225, 'ArmR'
# (blender: (his unarmed bool selector, its two leaves for up and down, the flat clip, uphill, downhill); see main)
# Standing with his weapon out: Link's own armed idles (the menu's plain idle held the sword 30 deg off in his hand and
# his hand 50 deg off yours, measured: the weapon bone is the clip's). His idle's first node is a bool selector on
# "Carrying" (the menu's "holding a pile of items" pose, which he never needs); it reads IsAttachedWeapon now (his
# weapons out, which the patch writes every frame; the game writes Carrying too, and on it the armed idle only showed
# after a fresh start of his body command, measured), and its true side goes to a float selector of
# that pose, now on Temperature, which the patch writes while he stands armed: the weapon's kind, +10 fused.
ARMED_WAIT, WAIT_PICK = 207, 336
DIVE_BOOL = 'Burning'   # (his high dive, under his fall: see main)
# Link has no whole-body armed idle: he plays Nml_Wait with both arms from these arm poses (his own tree, by WeaponType).
# (Made-up names here, "Sword_Wait" etc., aren't clips at all: a leaf with no clip plays nothing and he froze in the last
# pose he had, mid-stride after a walk, measured. Every name this script writes is checked against the clips now.)
WAITS = ((2001.0, 'A_Pose_Sword_Wait'), (2002.0, 'A_Pose_Lsword_Wait'), (2003.0, 'A_Pose_Spear_Wait'),
         (2011.0, 'A_Pose_Sword_Build_Wait'), (2012.0, 'A_Pose_Lsword_Build_Wait'))
SLOPES = {170: (223, (171, 173), 'Nml_Move_Walk', 'Nml_Move_Walk_Slope_U45', None),
          174: (226, (175, 177), 'Nml_Move_Run', 'Nml_Move_Run_Slope_U45', None)}

# Temperature on the shared movement selector (holds 14 and 20). Append
# rows only. BAEV and existing branches depend on stable node indices.
EXTRA_CLIPS = (
    (3070, 'A_Pose_Spear_Wait'),
    (3071, 'Spear_Lockon_Wait'),
    (3072, 'Squat_Spear_Wait_Upper'),
    (3073, 'Spear_Guard_Wait'),
    (3074, 'Spear_Guard_Hit'),
    (3075, 'Spear_Guard_Just'),
    (3076, 'Spear_Guard_Break'),
    (3077, 'Equip_Spear_On_Natural'),
    (3078, 'Equip_Spear_Off_Natural'),
    (3079, 'Spear_Attack_S1'),
    (3080, 'Spear_Attack_S2'),
    (3081, 'Spear_Attack_SF'),
    (3082, 'Spear_Attack_Dash'),
    (3083, 'Spear_Attack_Jump_D30'),
    (3084, 'Spear_Charge'),
    (3085, 'Spear_Charge_Wait'),
    (3086, 'Spear_Attack_Charge_Rush'),
    (3090, 'A_Pose_Horse_No_Rein_Wait'),
    (3091, 'A_Pose_Horse_No_Rein_Gear_1'),
    (3092, 'A_Pose_Horse_No_Rein_Gear_2'),
    (3093, 'Horse_Move_Gear_3'),
    (3094, 'Horse_Move_Gear_Top'),
    (3095, 'Horse_Move_Gear_2_Curve_L'),
    (3096, 'Horse_Move_Gear_2_Curve_R'),
    (3097, 'Horse_Move_Gear_3_Curve_L'),
    (3098, 'Horse_Move_Gear_3_Curve_R'),
    (3099, 'Horse_Dismount_L90'),
    (3100, 'Horse_Dismount_R90'),
    (3101, 'Horse_Dismount_B'),
)


def children(node):
    """A node's child nodes (not its frame controls)."""
    out = []
    for child in node.get('Body', {}).get('Child Nodes', []) or []:
        if isinstance(child, int):
            out.append(child)
        elif isinstance(child, dict):   # (a bool selector's are {'Condition True': n}, {'Condition False': n})
            out += [v for k, v in child.items() if k in ('Node Index', 'Condition True', 'Condition False') and isinstance(v, int)]
    return out


def reached(doc):
    """The nodes his commands can get to."""
    nodes = {node['Node Index']: node for node in doc['Nodes']}
    seen, todo = set(), [c['Node Index'] for c in doc['Commands']]
    while todo:
        i = todo.pop()
        if i in seen or i not in nodes:
            continue
        seen.add(i)
        body = nodes[i].get('Body', {})
        todo += children(nodes[i])
        for control in body.get('Frame Controls', []) or []:
            if isinstance(control, int):
                todo.append(control)
    return seen


BASE_SHA256 = {
    ASB: '2507a1737b3d19eb16f7af1853854c896c632ccb8ee154cf4831e028578952e3',
    PACK: 'c9a2bbc598bcf03e81bfd147b20a225a239bbf72144b63db56e9abfc75c4c32d',
    BAEV: 'c33ae433494796ae4b59754f4db6e3769b29ae825a3084f5cfa4e44fed05a810',
    ELINK: 'e1eda16f4a325a8b848974485282f193f1bf07e1656cd6fbf2bc659f8f58f987',
    SLINK: 'd907b34f0c663e9e035e418f5d188127fc3f1dfabed60ba28dbee76631dbaec1',
    SIZES: 'cd61b042367ca49b5b80cb9af156c696aede092ada0c7f6917b09990bae040f0',
    ACTOR_INFO: 'e0d0c5ab0fb89cb06a31e5cca4bce90577d4371bcf01b82953407679af89b653',
    GAME_INFO: 'b60c6a0ef20700bac71432cb1615fa866b61f7c4bc2dc8134760638aaeec6721',
    'Pack/ZsDic.pack.zs': 'b3fe439759d4ea1786d1ab8c62b75d6f713ac65ebf35c7d734f2ddfcc7a931d3',
    'Pack/Actor/Player.pack.zs': '182ba6f7bf2b6c9631fe2bce7d0e7c4fcbb2864c40879c8abd878785bf55a39e',
    'Model/Player_Animation.anim.bfres.zs': '95d780af476939eff0ffefba6505f95ae0d49cdda242706bdd880e6cd1482a97',
    'Model/Player_Demo_Animation.anim.bfres.zs': 'bfc0487858e7e94fca10ef1f9ddab0955ba5fb9b03e2644551b8db72fd26ebe1',
}


def _invalid_files(read):
    bad = []
    for name, expected in BASE_SHA256.items():
        try:
            if hashlib.sha256(read(name)).hexdigest() != expected:
                bad.append(name)
        except (KeyError, OSError, ValueError, OverflowError):
            bad.append(name)
    return bad


def validate_romfs_v143(romfs: Path) -> list[str]:
    """Return missing, modified or unreadable inputs. A broken index invalidates the dump."""
    try:
        return _invalid_files(romfs_reader(romfs))
    except (OSError, ValueError, TypeError, KeyError, AttributeError):
        return list(BASE_SHA256)


def romfs_reader(folder):
    if not (folder / 'romfs.bin').exists():
        for name in (ASB, PACK, BAEV):
            if (folder / alias(name)).exists():
                raise ValueError(f'companion resource conflicts with {alias(name)}')
        return lambda name: (folder / name).read_bytes()

    index = {f['path']: (f['offset'], f['size']) for f in json.loads((folder / 'index.json').read_text(encoding='utf-8'))['files']}
    added = {alias(p).casefold() for p in (ASB, PACK, BAEV)}
    new_keys = {zlib.crc32(alias(p).removesuffix('.zs').encode()) for p in (ASB, PACK, BAEV, ACTOR, SHOOTER)}
    for path in index:
        if path.casefold() in added or zlib.crc32(path.removesuffix('.zs').encode()) in new_keys:
            raise ValueError(f'companion resource conflicts with {path}')

    def read(path):
        offset, size = index[path]
        if offset < 0 or not 0 < size <= 64 << 20:
            raise ValueError(f'invalid index entry for {path}')
        with (folder / 'romfs.bin').open('rb') as data:
            data.seek(offset)
            return data.read(size)
    return read


def sarc(blob):
    """name -> bytes for a SARC archive (little endian)."""
    if len(blob) < 20 or blob[:4] != b'SARC':
        raise ValueError('Invalid SARC header')
    header = struct.unpack_from('<H', blob, 4)[0]
    data_start = struct.unpack_from('<I', blob, 0xc)[0]
    if header < 20 or header + 12 > len(blob) or blob[header:header + 4] != b'SFAT':
        raise ValueError('Invalid SARC allocation table')
    count = struct.unpack_from('<H', blob, header + 6)[0]
    names = header + 12 + 16 * count + 8
    if not names <= data_start <= len(blob) or blob[names-8:names-4] != b'SFNT':
        raise ValueError('Invalid SARC name table')
    entries = struct.iter_unpack('<IIII', blob[header + 12:names - 8])
    files = {}
    for _, attributes, start, end in entries:
        at = names + (attributes & 0xffff) * 4
        if at >= data_start or not start <= end <= len(blob) - data_start:
            raise ValueError('Invalid SARC entry bounds')
        name = blob[at:blob.index(b'\0', at, data_start)].decode()
        if not name or name in files:
            raise ValueError('Empty or duplicate SARC name')
        files[name] = blob[data_start + start:data_start + end]
    return files


def pack_actor(files):
    """Little-endian SARC with named entries, sorted by SFAT hash."""
    def key(name):
        h = 0
        for byte in name.encode():
            h = (101*h + byte) & 0xffffffff
        return h

    nodes, names, data = bytearray(), bytearray(), bytearray()
    for name in sorted(files, key=key):
        data.extend(bytes(-len(data) % 8))
        nodes.extend(struct.pack('<4I', key(name), 0x1000000 | (len(names) // 4),
                                 len(data), len(data) + len(files[name])))
        names.extend(name.encode() + b'\0')
        names.extend(bytes(-len(names) % 4))
        data.extend(files[name])
    base = (40 + len(nodes) + len(names) + 127) & ~127
    header = struct.pack('<4sHHIIHH4sHHI', b'SARC', 20, 0xfeff, base + len(data), base,
                         0x100, 0, b'SFAT', 12, len(files), 101)
    return (header + nodes + b'SFNT\x08\0\0\0' + names).ljust(base, b'\0') + data


def blur_refs(actor, param):
    """Rebuild the two string tables and flat Components map of the v143 actor BYML."""
    if zlib.crc32(actor) != 0x89d6cc1e:
        raise ValueError('unexpected PouchPlayer actor parameters')

    def strings(at):
        n = struct.unpack_from('<I', actor, at)[0] >> 8
        offsets = struct.unpack_from(f'<{n+1}I', actor, at + 4)
        return [actor[at+i:at+j-1] for i, j in zip(offsets, offsets[1:])]

    def table(values):
        body = bytearray()
        offsets = []
        for value in values:
            offsets.append(len(body))
            body.extend(value + b'\0')
        offsets.append(len(body))
        size = 4 * (len(values) + 2)
        return (struct.pack('<I', 0xc2 | len(values) << 8) +
                struct.pack(f'<{len(offsets)}I', *(size + i for i in offsets)) +
                body + bytes(-len(body) % 4))

    kt, st, root = struct.unpack_from('<3I', actor, 4)
    keys, values = strings(kt), strings(st)
    components = struct.unpack_from('<I', actor, root + 16)[0]
    refs = {keys[k & 0xffffff]: values[v] for k, v in struct.iter_unpack('<II', actor[components+4:])}
    for key, path in ((b'ASRef', ASB[:-3]), (b'ShooterRef', SHOOTER)):
        if refs[key] != b'?' + path.encode():
            raise ValueError(f'unexpected donor reference {key}')
        refs[key] = b'?' + alias(path).encode()
    refs[b'SwordBlurRef'] = b'?' + param.encode()
    refs[b'EffectBlur'] = b'?Effect/Blur/Player.wbr'
    category = values[struct.unpack_from('<I', actor, root + 8)[0]]
    keys = sorted([*refs, b'Category', b'Components'])
    values = sorted({*refs.values(), category})
    kt, st = table(keys), table(values)
    root = 16 + len(kt) + len(st)
    out = bytearray(struct.pack('<4s3I', actor[:4], 16, 16 + len(kt), root) + kt + st)
    out.extend(struct.pack('<6I', 0x2c1, 0xa0000000 | keys.index(b'Category'), values.index(category),
                           0xc1000000 | keys.index(b'Components'), root + 20, 0xc1 | len(refs) << 8))
    for key in sorted(refs):
        out.extend(struct.pack('<II', 0xa0000000 | keys.index(key), values.index(refs[key])))
    return bytes(out)


def actor_pack(read, dictionary):
    """Allow several of his shots in flight. Keep the menu scene for idle arrows."""
    import zstandard
    pack = zstandard.ZstdDecompressor(dict_data=dictionary).decompress(read(PACK), max_output_size=1 << 26)
    if zlib.crc32(pack) != 0x90293d11:
        raise ValueError('unexpected v143 PouchPlayer pack')
    files = sarc(pack)
    params = files.pop(SHOOTER)
    # Preserve all other shooter settings.
    def word(offset):
        return struct.unpack_from('<I', params, offset)[0]

    def field(node, key, kind):
        if params[node] != 0xc1:
            raise ValueError('expected shooter parameter dictionary')
        for i in range(word(node) >> 8):
            entry = node + 4 + 8 * i
            table = word(4)
            name = table + word(table + 4 + 4 * (word(entry) & 0xffffff))
            if params[name:params.index(b'\0', name)] == key and params[entry + 3] == kind:
                return entry + 4
        raise ValueError(f'missing shooter parameter {key}')

    settings = word(field(word(12), b'ShootableActorSettings', 0xc0))
    if params[:4] != b'YB\x07\x00' or word(settings) != 0x1c0 or params[settings + 4] != 0xc1 or pack.count(params) != 1:
        raise ValueError('unexpected PouchPlayer shooter layout')
    actor = word(settings + 8)
    edited = bytearray(params)
    for key in (b'CreateNumOnInitialization', b'MaxActors'):
        offset = field(actor, key, 0xd1)
        if word(offset) != 1:
            raise ValueError('unexpected arrow pool size')
        struct.pack_into('<I', edited, offset, 6)
    files[alias(SHOOTER)] = edited
    param = 'Component/SwordBlurParam/Player.game__component__SwordBlurParam.bgyml'
    player = zstandard.ZstdDecompressor(dict_data=dictionary).decompress(
        read('Pack/Actor/Player.pack.zs'), max_output_size=1 << 26)
    files[param] = sarc(player)[param]
    donor = files.pop(ACTOR)
    files[alias(ACTOR)] = blur_refs(donor, param)
    rebuilt = pack_actor(files)
    if sarc(rebuilt) != files:
        raise ValueError('actor pack round trip failed')
    return rebuilt, len(files[alias(ACTOR)]) - len(donor)


def combat_effects(blob):
    """Expose six visual leaves to PauseMenuPlayer. Leave triggers and original call indices intact."""
    # Offsets below are for the v143 ELink2 Product.140 table only.
    if blob[:4] != b'XLNK' or zlib.crc32(blob) != 0x466edf34:
        raise ValueError('unexpected v143 ELink table')

    def word(data, offset):
        return struct.unpack_from('<I', data, offset)[0]

    def name(data, call):
        start = word(data, 0x58) + word(call, 0)
        return data[start:data.index(b'\0', start)]

    def calls(data, user):
        count = word(data, user + 8)
        # User header, local property names, nine parameters, sorted u16 indices, calls.
        index = user + 56 + 8 * (word(data, user + 4) & 0xffff) + 36
        start = index + 4 * ((count + 1) // 2)
        records = [data[start + 48*i:start + 48*(i+1)] for i in range(count)]
        keys = [name(data, record) for record in records]
        order = struct.unpack_from(f'<{count}H', data, index)
        assets = sorted(word(r, 8) & 0xffff for r in records if word(r, 8) & 0xffff != 0xffff)
        if (sorted(order) != list(range(count)) or [keys[i] for i in order] != sorted(keys)
                or assets != list(range(word(data, user + 12)))):
            raise ValueError(f'invalid ELink user at {user:#x}')
        return index, start + 48 * count, records

    users = word(blob, 0x48)
    offsets = 0x60 + users * 4
    hashes = struct.unpack_from(f'<{users}I', blob, 0x60)
    target = word(blob, offsets + 8 * hashes.index(zlib.crc32(b'PauseMenuPlayer')))
    index, end, records = calls(blob, target)
    # Large ring, dust, contact flash, small sparks, then left and right spins.
    keys = ('大_衝撃波', '大_煙', '大_火花とヒット', '小_火花', 'Kaitengiri_1_L', 'Kaitengiri_1')
    sources = (0x109ac4, 0x109af4, 0x109b24, 0x109b54, 0x1c232c, 0x1c23bc)
    assets = word(blob, target + 12)
    for key, offset in zip(keys, sources):
        leaf = bytearray(blob[offset:offset + 48])
        if name(blob, leaf) != key.encode() or word(leaf, 8) >= 0xffff or word(leaf, 40) != 0xffffffff:
            raise ValueError(f'unexpected effect leaf {key}')
        struct.pack_into('<I', leaf, 8, assets)
        struct.pack_into('<i', leaf, 16, -1)  # direct call, no parent selector
        records.append(leaf)
        assets += 1

    order = sorted(range(len(records)), key=lambda i: name(blob, records[i]))
    block = struct.pack(f'<{len(order)}H', *order) + b''.join(records)
    delta = len(block) - (end - index)
    edited = bytearray(blob[:index] + block + blob[end:])
    struct.pack_into('<II', edited, target + 8, len(records), assets)
    # Only the file length, absolute table offsets and this user's trigger offset move.
    pointers = range(offsets, offsets + users * 8, 8)
    for at in [4, 0x50, 0x58, target + 0x30] + [p for p in pointers if word(blob, p) > target]:
        struct.pack_into('<I', edited, at, word(blob, at) + delta)
    for at in pointers:
        old = calls(blob, word(blob, at))[2]
        new = calls(edited, word(edited, at))[2]
        if old != new[:len(old)] or any(name(blob, r) != name(edited, r) for r in old):
            raise ValueError('changed an existing ELink call')
    return bytes(edited)


def combat_sounds(blob):
    """Append direct sounds without changing selectors or the order of tied keys."""
    if (struct.unpack_from('<4sII', blob) != (b'XLNK', 0x812364, 0x21)
            or zlib.crc32(blob) != 0x0b01d574):
        raise ValueError('unexpected v143 SLink table')

    def u64(at):
        return struct.unpack_from('<Q', blob, at)[0]

    def string(offset):
        start = pool + offset
        return blob[start:blob.index(b'\0', start)]

    def key(call):
        return string(struct.unpack_from('<Q', call)[0])

    count, pool = u64(0x48), u64(0x58)
    hashes = struct.unpack_from(f'<{count}I', blob, 0x60)
    pointers = 0x60 + count * 4
    users = struct.unpack_from(f'<{count}Q', blob, pointers)
    target = users[hashes.index(zlib.crc32(b'PauseMenuPlayer'))]
    # No local properties, ten user parameters. Keep the original index
    # permutation as the input to the stable sort (six duplicate names).
    index = target + 56 + 40
    order = list(struct.unpack_from('<650H', blob, index))
    start = index + 2 * len(order)
    end = start + 48 * len(order)
    keys = [key(blob[i:i+48]) for i in range(start, end, 48)]
    sources = (
        (0xad564, 'GuardJust', 'Shield_JustGird'),
        (0xadd44, 'ガード', 'DummyBlank'),
        (0xae734, 'ガード(矢)_00', 'Guard_00'),
        (0x4ccbd0, 'Swim_Start', 'Pl_Water_Swim_Start_00'),
        (0x4cc840, 'ComeHere', 'Player_CallHorseFingerWhistleShort'),
        (0x4d94d0, 'SurfBrake_01', 'Pl_SurfFast_Low00'),
        (0x4d4a90, 'SurfJumpAttack', 'Pl_SurfJumpAttack00'),
        (0x4d95c0, 'SurfLand_Shield_Metal', 'Fol_Obj_Land_Small_Metal_00'),
        (0x4d95f0, 'SurfLand_Shield_Wood', 'Fol_Mt_Land_Middle_WoodThin_02'),
        (0x4d9620, 'SurfLand_Shield_Stone', 'Fol_Mt_Land_Small_Soil_00'),
    )
    blocks, leaves = bytearray(), bytearray()
    word_count, block_count = struct.unpack_from('<II', blob, 0x0c)
    assets, insert = 0x5628, u64(0x18)
    tail = b'Guard_Metal_Metal_00\0'.ljust(24, b'\0')
    for j, (at, name, runtime) in enumerate(sources):
        leaf = bytearray(blob[at:at+48])
        block = assets + u64(at + 32)
        mask = u64(block)
        words = iter(struct.unpack_from(f'<{mask.bit_count()}I', blob, block + 8))
        params = {bit: next(words) for bit in range(64) if mask & (1 << bit)}
        if (key(leaf) != name.encode() or key(leaf) in keys or struct.unpack_from('<I', leaf, 8)[0] >= 0xffff
                or struct.unpack_from('<I', leaf, 24)[0] != zlib.crc32(key(leaf))
                or params[1] >> 24 != 1 or string(params[1] & 0xffffff) != runtime.encode()):
            raise ValueError(f'unexpected sound leaf {name}')
        # Both guards use the resident metal clang. The menu user lacks
        # the normal guard's material selector and the scrape's speed input.
        if name in ('GuardJust', 'ガード', 'SurfBrake_01'):
            if name == 'SurfBrake_01':
                params[3], params[4] = 0x1b, 4
            else:
                params[1] = 0x01000000 | (len(blob) - pool)
                if name == 'ガード':
                    del params[22]
                else:
                    # v143 DVT: Volume 1.0, Pitch 1.36, default Lpf 0.0.
                    # Explicit Lpf keeps the following sections 8-byte aligned.
                    params[3], params[4], params[5] = 4, 0x178, 0
            struct.pack_into('<Q', leaf, 32, insert + len(blocks) - assets)
            word_count += len(params)
            block_count += 1
            mask = sum(1 << bit for bit in params)
            blocks.extend(struct.pack(f'<Q{len(params)}I', mask, *(params[k] for k in sorted(params))))
        struct.pack_into('<H', leaf, 8, 488 + j)
        struct.pack_into('<i', leaf, 16, -1)
        struct.pack_into('<Q', leaf, 40, 0xffffffff)
        leaves.extend(leaf)
        order.append(len(keys))
        keys.append(key(leaf))

    order.sort(key=keys.__getitem__)
    lookup = struct.pack(f'<{len(order)}H', *order)
    edited = bytearray(blob[:insert] + blocks + blob[insert:index] + lookup +
                       blob[start:end] + leaves + blob[end:] + tail)
    shift = len(blocks)
    delta = len(lookup) + len(leaves) - (start - index)
    for i, user in enumerate(users):
        struct.pack_into('<Q', edited, pointers + 8*i, user + shift + (delta if user > target else 0))
    for at in (0x18, 0x20, 0x40, 0x50, 0x58):
        struct.pack_into('<Q', edited, at, u64(at) + shift + (delta if at >= 0x50 else 0))
    struct.pack_into('<I', edited, 4, len(edited))
    struct.pack_into('<II', edited, 0x0c, word_count, block_count)
    struct.pack_into('<II', edited, target + shift + 8, 660, 498)
    struct.pack_into('<Q', edited, target + shift + 0x30, u64(target + 0x30) + delta)
    return bytes(edited)


def clone_row(blob, path):
    """Append the last-sorting alias to a v143 BYML string table and root array.

    The extra string and its offset shift the pre-root u64 pool by 16 bytes.
    The array gains a padded type and a pointer, shifting nested nodes by 24.
    All original string indices and shared container identities stay valid.
    """
    def word(at):
        return struct.unpack_from('<I', blob, at)[0]

    crc, row_size = {ACTOR_INFO: (0xcbba1eef, 164), GAME_INFO: (0x11d02b24, 20)}[path]
    if blob[:4] != b'YB\x07\0' or zlib.crc32(blob) != crc:
        raise ValueError(f'unexpected v143 {path}')
    strings, root = word(8), word(12)
    count, rows = word(strings) >> 8, word(root) >> 8
    offsets = struct.unpack_from(f'<{count+1}I', blob, strings+4)
    end = strings + offsets[-1]
    name = ALIAS.encode() + b'\0'
    if (blob[strings] != 0xc2 or blob[root] != 0xc0 or rows != 15376 or len(name) != 12
            or name <= blob[strings+offsets[-2]:end]):
        raise ValueError('expected an append-only actor alias')
    pointers = root + 4 + rows
    tail = pointers + 4 * rows
    edited = bytearray(blob[:strings])
    edited.extend(struct.pack('<I', word(strings) + 256))
    edited.extend(struct.pack(f'<{count+2}I', *(v + 4 for v in offsets), offsets[-1] + 16))
    edited.extend(blob[strings+offsets[0]:end] + name + blob[end:root])
    edited.extend(struct.pack('<I', word(root) + 256))
    edited.extend(blob[root+4:pointers] + b'\xc1\0\0\0')
    edited.extend(blob[pointers:tail] + struct.pack('<I', len(blob) + 24) + blob[tail:])
    struct.pack_into('<I', edited, 12, root + 16)

    # Walk the original graph. Only typed pointers move; a scalar can have
    # exactly the same bits as a valid address.
    seen, pending = set(), [root]
    while pending:
        node = pending.pop()
        if node in seen:
            continue
        seen.add(node)
        n = word(node) >> 8
        if blob[node] == 0xc0:
            base = node + 4 + ((n + 3) & ~3)
            fields = ((blob[node+4+i], base + 4*i) for i in range(n))
        else:
            fields = ((blob[node+7+8*i], node+8+8*i) for i in range(n))
        for kind, at in fields:
            ptr = word(at)
            if kind in (0xc0, 0xc1):
                if ptr < tail or blob[ptr] != kind:
                    raise ValueError('unexpected RSDB container')
                pending.append(ptr)
                ptr += 24
            elif kind == 0xd5:
                if not end <= ptr <= root - 8 or ptr % 8:
                    raise ValueError('unexpected RSDB uint64')
                ptr += 16
            else:
                continue
            struct.pack_into('<I', edited, at + (20 if node == root else 24), ptr)

    donor = word(pointers + 4 * 11265)
    field = donor + row_size - 4
    index = word(field)
    if (blob[donor] != 0xc1 or 4 + 8 * (word(donor) >> 8) != row_size or blob[field-1] != 0xa0
            or blob[strings+offsets[index]:strings+offsets[index+1]] != b'PouchPlayer\0'):
        raise ValueError('unexpected RSDB donor')
    edited.extend(edited[donor+24:field+24] + struct.pack('<I', count))
    return bytes(edited)


def resource_sizes(table, additions, replacements):
    """Merge one sorted hash array, preserving the named collision section."""
    if (table[:10] != b'RESTBL\x01\0\0\0' or zlib.crc32(table) != 0xb31555fa
            or struct.unpack_from('<3I', table, 10) != (160, 379283, 32)):
        raise ValueError('unexpected v143 resource table')
    tail = table[-32*164:]
    named = {zlib.crc32(tail[i:i+160].split(b'\0')[0]) for i in range(0, len(tail), 164)}
    pairs = dict(struct.iter_unpack('<II', table[22:-len(tail)]))
    seen = set()
    for name in [*additions, *replacements]:
        key = zlib.crc32(name.encode())
        if key in seen or key in named:
            raise ValueError(f'CRC collision for {name}')
        seen.add(key)
        old, new = (None, additions[name]) if name in additions else replacements[name]
        if pairs.get(key) != old or (old and new < old):
            raise ValueError(f'unexpected resource allocation for {name}')
        pairs[key] = new
    result = bytearray(table[:22])
    struct.pack_into('<I', result, 14, len(pairs))
    for key in sorted(pairs):
        result.extend(struct.pack('<II', key, pairs[key]))
    return result + tail


def companion_graph(doc):
    """Repurpose only the companion's copy of the inventory animation tree."""
    nodes = {node['Node Index']: node for node in doc['Nodes']}
    root = nodes.get(ROOT, {})
    entries = {c.get('Condition'): c for c in root.get('Body', {}).get('Child Nodes', [])}
    if root.get('Node Type') != 'IntSelector' or sorted(k for k in entries if k is not None) != [1, 2, 3, 4, 5]:
        sys.exit('PauseMenuWait\'s first node is not the expected HoldAnimationType selector: not the 1.4.3 ASB?')
    for case, (clip, now) in CASES.items():
        leaf = min((n for n in doc['Nodes'] if n['Node Type'] == 'SkeletalAnimation' and n['Body'].get('Animation') == clip),
                   key=lambda n: n['Node Index'], default=None)
        if leaf is None:
            sys.exit(f'no {clip} clip: not the 1.4.3 ASB?')
        leaf['Body']['Animation'] = now
        entries[case]['Node Index'] = leaf['Node Index']
        entries[case]['Condition'] = case + CASE_SHIFT
    # The root keeps the loop phase when it switches (Is Sync): run and sprint flow into each other instead of restarting
    # his stride, which made his body snap. (Only a command's first node can sync: those are the ones with Sync Controls.
    # It reaches through everything below, so the patch starts an emote only when his loop is about to wrap.)
    root['Body']['Is Sync'] = True
    use = nodes.get(USE_ITEM, {})
    uses = {c.get('Condition'): c['Node Index'] for c in use.get('Body', {}).get('Child Nodes', []) if 'Condition' in c}
    if use.get('Node Type') != 'StringSelector' or any(k not in uses for k in USES):
        sys.exit('the UseItem tree is not the expected one: not the 1.4.3 ASB?')
    for value, now in USES.items():
        leaf = nodes[uses[value]]
        if leaf['Node Type'] != 'SkeletalAnimation':
            sys.exit(f'UseItem {value} is not a single clip: not the 1.4.3 ASB?')
        leaf['Body']['Animation'] = now
    still = nodes.get(STILL, {})
    lift = next((g for g in doc['Bone Groups'] if g['Name'] == 'Lift'), None)
    standing = nodes.get(still.get('Body', {}).get('Child Nodes', [None, None])[1], {})
    if still.get('Node Type') != 'BoneBlender' or lift is None or standing.get('Body', {}).get('Animation') != 'Nml_Wait':
        sys.exit('no free bone blender over a standing clip: not the 1.4.3 ASB?')
    lift['Unknown'] = 0   # bones it doesn't list: from his tree (it was 1: his arms took the standing pose, a Naruto run)
    for bone in lift['Bones']:
        bone['Unknown'] = 1.0 if bone['Name'] in ('Skl_Root', 'Root') else 0.0
    still['Body']['Bone Group Name'] = 'Lift'
    still['Body']['Child Nodes'] = [standing['Node Index'], ROOT]
    next(c for c in doc['Commands'] if c['Name'] == 'PauseMenuWait')['Node Index'] = STILL
    still_emotes = nodes.get(STILL_EMOTES, {})
    if still_emotes.get('Node Type') != 'BoneBlender':
        sys.exit('no second bone blender for the emotes: not the 1.4.3 ASB?')
    for key in ('Bone Group Name', 'Unknown 1', 'Blend Rate', 'Unknown 3', 'Unknown 4'):
        still_emotes['Body'][key] = still['Body'][key]
    still_emotes['Body']['Child Nodes'] = [standing['Node Index'], USE_ITEM]
    next(c for c in doc['Commands'] if c['Name'] == 'UseItem')['Node Index'] = STILL_EMOTES
    bools = [b['Name'] for b in doc['Blackboard']['bool']]
    strings = [b['Name'] for b in doc['Blackboard']['string']]
    for kind, (leaf, clip) in UPPER.items():
        if nodes[leaf]['Node Type'] != 'SkeletalAnimation':
            sys.exit(f'node {leaf} is not a clip: not the 1.4.3 ASB?')
        nodes[leaf]['Body']['Animation'] = clip
    for case, (armed, (first, second)) in ARMED.items():
        base = entries[case - CASE_SHIFT]['Node Index']
        if nodes[armed]['Node Type'] != 'BoolSelector' or any(nodes[k]['Node Type'] != 'StringSelector' for k in (first, second)):
            sys.exit('the weapon poses are not the expected nodes: not the 1.4.3 ASB?')
        for node, param in ((armed, bools.index('IsAttachedWeapon')), (first, strings.index('Arrow')), (second, strings.index('Arrow'))):
            nodes[node]['Body']['Parameter']['Blackboard Index'] = param
            nodes[node]['Body']['Parameter']['Select Flag'] = 'SelectOnUpdate'   # (drawn mid-run: switch now, not next time)
        nodes[armed]['Body']['Child Nodes'] = [{'Condition True': first}, {'Condition False': base}]
        nodes[first]['Body']['Child Nodes'] = [{'Condition': 'Lsword', 'Node Index': UPPER['Lsword'][0]},
                                               {'Default': nodes[first]['Body']['Child Nodes'][1]['Default'], 'Node Index': second}]
        nodes[second]['Body']['Child Nodes'] = [{'Condition': 'Spear', 'Node Index': UPPER['Spear'][0]},
                                                {'Default': nodes[second]['Body']['Child Nodes'][1]['Default'], 'Node Index': UPPER['Sword'][0]}]
        entries[case - CASE_SHIFT]['Node Index'] = armed
    equip = nodes.get(EQUIP, {})
    cases = equip.get('Body', {}).get('Child Nodes', [])
    if (equip.get('Node Type') != 'IntSelector' or len(cases) != len(EQUIP_CLIPS) or 'Default' not in cases[-1] or
            any(nodes[leaf]['Node Type'] != 'SkeletalAnimation' or nodes[leaf]['Body'].get('Frame Controls') for _, leaf, _ in EQUIP_CLIPS)):
        sys.exit('no free selector and clips for drawing his weapons: not the 1.4.3 ASB?')
    equip['Body']['Parameter']['Select Flag'] = 'NoSelectOnUpdate'   # (picked when the emote starts)
    for entry, (value, leaf, clip) in zip(cases, EQUIP_CLIPS):
        nodes[leaf]['Body']['Animation'] = clip
        entry['Node Index'] = leaf
        if value is not None:
            entry['Condition'] = value
    next(c for c in use['Body']['Child Nodes'] if c.get('Condition') == EQUIP_USE)['Node Index'] = EQUIP
    # Pairs of the same pose (the same clip and frame controls, a tag picks which one, for the menu's own blends): both
    # to the first, so the second one's free. (Out of free clips for his climbs; a node of our own crashed the game.)
    paired = set()
    for n in doc['Nodes']:
        kids = n['Body'].get('Child Nodes') or [] if n['Node Type'] == 'PreviousTagSelector' else []
        leaves = [nodes[c['Node Index']] for c in kids if isinstance(c, dict) and 'Node Index' in c]
        if (len(leaves) > 1 and len(leaves) == len(kids) and all(l['Node Type'] == 'SkeletalAnimation' for l in leaves) and
                len({(l['Body'].get('Animation'), json.dumps(l['Body'].get('Frame Controls'))) for l in leaves}) == 1):
            for c in kids[1:]:
                paired.add(c['Node Index']); c['Node Index'] = kids[0]['Node Index']
    taken = reached(doc)

    def plain_loop(leaf):   # no frame controls, or only a frame controller that loops the whole clip at rate 1
        return all(nodes[c]['Node Type'] == 'FrameController' and nodes[c]['Body'].get('Loop Num') == -1 and
                   nodes[c]['Body'].get('Animation Rate') == 1.0 for c in leaf['Body'].get('Frame Controls') or [])
    unused = [n for n in doc['Nodes'] if n['Node Type'] == 'SkeletalAnimation' and n['Node Index'] not in taken]
    # (the plain loops without events first, as before; then the others: clip() takes their frame controls and events off)
    first = [n for n in unused if plain_loop(n) and not n['Body'].get('Events')]
    free = first + [n for n in unused if not plain_loop(n) and not n['Body'].get('Events')] + [n for n in unused if n['Body'].get('Events')]
    free = [n for n in free if n['Node Index'] not in paired] + [n for n in free if n['Node Index'] in paired]   # (the pairs' last: the others stay where they were)
    pickers = [n for n in doc['Nodes'] if n['Node Type'] == 'BoolSelector' and n['Node Index'] not in taken]
    fall = entries[5]   # (keyed by the original cases: 5 is his fall, at 15 now)
    if len(free) < 12 or len(pickers) < 7 or nodes[fall['Node Index']]['Node Type'] != 'SkeletalAnimation':
        sys.exit(f'no free bool selectors and clips for swimming and climbing ({len(free)} clips, {len(pickers)} selectors): not the 1.4.3 ASB?')
    guard, shield, shield2, fire, fire2, fire3 = pickers[:6]
    clips = iter(free)

    def pick(node, param, if_true, if_false):
        node['Body']['Parameter'] = {'Blackboard Index': bools.index(param), 'Type': 'bool', 'Select Flag': 'SelectOnUpdate'}
        node['Body']['Child Nodes'] = [{'Condition True': if_true}, {'Condition False': if_false}]

    def clip(name):
        leaf = next(clips)   # (a new node of our own crashed the game as he spawned: only free ones, 2026-11-06)
        leaf['Body']['Animation'] = name
        # (a menu pose's frame controller plays it once and holds it: his swim froze, its clock at 1.0, seen, also with the
        # end moved to the clip's end. None, as his walk has: then it loops)
        leaf['Body'].pop('Frame Controls', None)
        leaf['Body'].pop('Events', None)   # (a reused clip's own sounds and effects: not his)
        print(f'{name}: node {leaf["Node Index"]}')
        return leaf['Node Index']
    G, S, F = LOOP_BOOLS
    pick(fire, F, clip('Float_Glide_N'), clip('Swim_Wait'))
    group = next((g for g in doc['Bone Groups'] if g['Name'] == CLIMB_GROUP), None)
    holds = [nodes.get(RIGHT_STILL, {}), nodes.get(CLIMB_STILL, {})]
    if group is None or not any(b['Name'] == 'Root' for b in group['Bones']) or any(h.get('Node Type') != 'BoneBlender' for h in holds) or {RIGHT_STILL, CLIMB_STILL} & taken:
        sys.exit('no free bone blenders and group for climbing: not the 1.4.3 ASB?')
    group['Unknown'] = 0
    for bone in group['Bones']:
        bone['Unknown'] = 1.0 if bone['Name'] == 'Root' else 0.0
    for hold in holds:
        for key in ('Unknown 1', 'Blend Rate', 'Unknown 3', 'Unknown 4'):
            hold['Body'][key] = still['Body'][key]
        hold['Body']['Bone Group Name'] = CLIMB_GROUP
    holds[0]['Body']['Child Nodes'] = [standing['Node Index'], clip('Climb_Wall_Move_R')]
    pick(fire2, F, RIGHT_STILL, clip('Sword_Attack_S1'))
    pick(shield, S, fire2['Node Index'], fire['Node Index'])
    pick(fire3, F, clip('Swim_Move_Slow_F'), fall['Node Index'])
    climb = nodes.get(CLIMB_PICK, {})
    if (climb.get('Node Type') != 'FloatSelector' or CLIMB_PICK in taken or len(climb['Body'].get('Child Nodes', [])) != 4 or
            'Default' not in climb['Body']['Child Nodes'][3] or doc['Blackboard']['float'][0]['Name'] != 'Temperature'):
        sys.exit('no free float selector for climbing: not the 1.4.3 ASB?')
    climb['Body']['Parameter'] = {'Blackboard Index': 0, 'Type': 'float', 'Select Flag': 'SelectOnUpdate'}
    for entry, temp, name in zip(climb['Body']['Child Nodes'], CLIMB_TEMPS, ('Climb_Wall_Move_U', 'Climb_Wall_Move_D', 'Climb_Wall_Move_L')):
        entry.update({'Condition Min': temp - 0.5, 'Condition Max': temp + 0.5, 'Node Index': clip(name)})
    climb['Body']['Child Nodes'][3]['Node Index'] = clip('Climb_Wall_Move_N_FootL')
    climb['Body']['Child Nodes'].insert(3, {'Condition Min': CLIMB_EDGE - 0.5, 'Condition Max': CLIMB_EDGE + 0.5, 'Node Index': clip('Climb_Wall_Ed_Edge_L')})
    climb['Body']['Child Nodes'].insert(4, {'Condition Min': CLIMB_JUMP - 0.5, 'Condition Max': CLIMB_JUMP + 0.5, 'Node Index': clip('Climb_Wall_Jump_U_FootL')})
    holds[1]['Body']['Child Nodes'] = [standing['Node Index'], CLIMB_PICK]
    pick(shield2, S, CLIMB_STILL, fire3['Node Index'])
    pick(guard, G, shield['Node Index'], shield2['Node Index'])
    fall['Node Index'] = guard['Node Index']
    # Swimming and gliding (WeaponFire) his whole tree plays without the bone blender over it: the blender's standing root
    # bones took the swim clip's tilt away, and he swam upright, arms and face up (seen). Treading water stays under it
    # (without, its own root bones sank him, seen)
    water = pickers[6]
    # (on "Burning", which the patch writes with WeaponFire, and for his high dive too: its clip tips him head first in its
    # root bones, and under the blender he dived upright, measured)
    pick(water, DIVE_BOOL, ROOT, STILL)
    next(c for c in doc['Commands'] if c['Name'] == 'PauseMenuWait')['Node Index'] = water['Node Index']
    if (taken & {n['Node Index'] for n in (guard, shield, shield2, fire, fire2, fire3, water)} | ({CLIMB_PICK, RIGHT_STILL, CLIMB_STILL} & taken)) or ROOT in reached({'Nodes': doc['Nodes'], 'Commands': [{'Node Index': guard['Node Index']}]}):
        sys.exit('the loops would loop back into his tree')
    carry, pick_wait = nodes.get(ARMED_WAIT, {}), nodes.get(WAIT_PICK, {})
    true = next((c for c in carry.get('Body', {}).get('Child Nodes', []) if 'Condition True' in c), None)
    parents = [n['Node Index'] for n in doc['Nodes'] if WAIT_PICK in children(n)]
    if (carry.get('Node Type') != 'BoolSelector' or carry['Body']['Parameter'].get('Blackboard Index') != bools.index('Carrying') or
            true is None or pick_wait.get('Node Type') != 'FloatSelector' or len(pick_wait['Body']['Child Nodes']) != 4 or
            'Default' not in pick_wait['Body']['Child Nodes'][3] or parents != [true['Condition True']]):
        sys.exit('no free selector for his armed idle: not the 1.4.3 ASB?')
    sword = clip(WAITS[0][1])
    pick_wait['Body']['Parameter'] = {'Blackboard Index': 0, 'Type': 'float', 'Select Flag': 'SelectOnUpdate'}
    pick_wait['Body']['Child Nodes'] = ([{'Condition Min': t - 0.5, 'Condition Max': t + 0.5, 'Node Index': sword if name == WAITS[0][1] else clip(name)}
                                         for t, name in WAITS] + [{'Default': pick_wait['Body']['Child Nodes'][3]['Default'], 'Node Index': sword}])
    true['Condition True'] = WAIT_PICK
    carry['Body']['Parameter'] = {'Blackboard Index': bools.index('IsAttachedWeapon'), 'Type': 'bool', 'Select Flag': 'SelectOnUpdate'}
    # His high dive into water (Link's WaterDiveJump: Swim_Dive_St once, at 0.55, then held): his fall, with "Burning" (which
    # the menu never needs) on, while he drops 6.5 m+ into water. Its selector is one the armed idle above set free (the
    # menu's carry poses); its leaf keeps a frame controller of its own, which plays the clip once (stripped, it would loop
    # and throw his arms forward again every second)
    now = reached(doc)
    dive = next((n for n in doc['Nodes'] if n['Node Type'] == 'BoolSelector' and n['Node Index'] not in now), None)
    held = next((n for n in clips if any(nodes[c]['Node Type'] == 'FrameController' for c in n['Body'].get('Frame Controls') or [])), None)
    if dive is None or held is None or held['Node Index'] in now:
        sys.exit('no free selector and clip for his dive: not the 1.4.3 ASB?')
    held['Body']['Animation'] = 'Swim_Dive_St'
    held['Body'].pop('Events', None)
    held['Body']['Frame Controls'] = [c for c in held['Body']['Frame Controls'] if nodes[c]['Node Type'] == 'FrameController'][:1]   # (not its start frame)
    nodes[held['Body']['Frame Controls'][0]]['Body'].update({'Animation Rate': 0.55, 'Start Frame': 0.0, 'End Frame': -1.0, 'Loop Flags': 0, 'Loop Num': -1})
    print(f'Swim_Dive_St: node {held["Node Index"]} (played once), picked by node {dive["Node Index"]}')
    falls = fire3['Body']['Child Nodes'][1]   # (his plain fall: the loops' bools all off)
    pick(dive, DIVE_BOOL, held['Node Index'], falls['Condition False'])
    falls['Condition False'] = dive['Node Index']
    # Slopes: Link's walk and run blend into their up and down 45-degree versions (longer, slower steps uphill) by the
    # slope's grade, in a one-dimensional blender: uphill -45..-15, flat -45..45, downhill 15..45 (as Link's own, which
    # reads PerimeterGrade: negative is uphill). His tree's four such blenders are the menu's "Lift" poses (holding an
    # item up), a command he never gets; two of them take his walk and run (unarmed), on Temperature, which the patch
    # writes as the grade while he walks or runs (it writes the climbs' values on it while he climbs).
    nodes = {n['Node Index']: n for n in doc['Nodes']}
    for blender, (sel, leaves, flat, up, down) in SLOPES.items():
        b, s_ = nodes[blender], nodes[sel]
        false = next(c for c in s_['Body']['Child Nodes'] if 'Condition False' in c)
        if (b['Node Type'] != 'OneDimensionalBlender' or len(b['Body']['Child Nodes']) != 2 or
                nodes[false['Condition False']]['Body'].get('Animation') != flat or
                any(nodes[l]['Node Type'] != 'SkeletalAnimation' or not nodes[l]['Body'].get('Animation', '').startswith('Lift_') for l in leaves)):
            sys.exit('no free blender for the slope clips: not the 1.4.3 ASB?')
        # (both of the blender's own leaves: a blender's clips carry Sync Controls, his walk's leaf has none, and with it
        # under the blender the game crashed as he spawned; a third child crashed it too: it keeps the two it had. So:
        # uphill, and the flat clip again, with the flat leaf's events (his steps) and frame controls)
        flat_body = nodes[false['Condition False']]['Body']
        for leaf, clip in zip(leaves, (up, flat)):
            body = nodes[leaf]['Body']
            body['Animation'] = clip
            body.pop('Frame Controls', None)
            body.pop('Events', None)   # (the lift's own sounds: not his)
            nodes[leaf].pop('Sync Controls', None)   # (the Lift command's sync: under his walk command it crashed him at spawn)
            if clip == flat:
                for key in ('Frame Controls', 'Events'):
                    if flat_body.get(key): body[key] = list(flat_body[key])
        b['Body']['Parameter'] = {'Blackboard Index': 0, 'Type': 'float', 'Select Flag': 'SelectOnUpdate'}
        b['Body']['Child Nodes'] = [{'Condition Min': -45.0, 'Condition Max': -15.0, 'Node Index': leaves[0]},
                                    {'Condition Min': -45.0, 'Condition Max': 45.0, 'Node Index': leaves[1]}]
        false['Condition False'] = blender
    # Case 14 keeps the celebration as its default. The unused Lift selector
    # lets us choose a crouch or targeting pose without growing the tree or losing any emotes.
    squat = nodes[178]
    lift_cmd = next(c for c in doc['Commands'] if c['Name'] == 'Lift')
    if lift_cmd['Node Index'] != 178 or squat['Node Type'] != 'FloatSelector':
        sys.exit('unexpected Lift tree for sneaking')
    cases = squat['Body']['Child Nodes']
    lift_cmd['Node Index'] = cases[-1]['Node Index']
    squat.pop('Sync Controls', None)
    # Two pairs of identical cold/hot menu poses use separate frame
    # controllers with identical settings. Share each original pair.
    for parent, original in ((276, 271), (307, 302)):
        copy, source = nodes[parent], nodes[original]
        if copy['Node Type'] != 'BoolSelector' or copy['Body']['Parameter'] != source['Body']['Parameter']:
            sys.exit('unexpected menu selector for guard')
        for a, b in zip(children(copy), children(source)):
            left, right = nodes[a]['Body'], nodes[b]['Body']
            if (left['Animation'] != right['Animation'] or
                    [nodes[c]['Body'] for c in left['Frame Controls']] != [nodes[c]['Body'] for c in right['Frame Controls']]):
                sys.exit('menu poses differ')
        copy['Body']['Child Nodes'] = source['Body']['Child Nodes']
    # Reuse identical face clips, including their voice events and timing.
    # Keep each simultaneous node's material track and random selection.
    def face_body(i):
        body = nodes[i]['Body'].copy()
        for key in ('Events', 'Frame Controls'):
            body[key] = [nodes[k]['Body'] for k in body.get(key, [])]
        return body

    for parent, old, shared in ((7, 8, 5), (15, 16, 13), (20, 21, 13), (23, 24, 13), (117, 118, 72)):
        tracks = nodes[parent]['Body']['Child Nodes']
        if tracks[0] != old or face_body(old) != face_body(shared):
            sys.exit('unexpected face track for sword attacks')
        tracks[0] = shared
    hot = nodes[389]['Body']['Child Nodes']
    if (children(nodes[389]) != [391, 283] or
            nodes[391]['Body']['Animation'] != nodes[283]['Body']['Animation'] or
            nodes[391]['Body']['Frame Controls'] != nodes[283]['Body']['Frame Controls'][::-1]):
        sys.exit('unexpected hot weapon pose')
    hot[0]['Node Index'] = 283
    # Lift is unused on the companion. Its other branch already points
    # to the running slope blend. The repeat meal's right hand has zero
    # probability. Reuse those three leaves for alternating wind-ups.
    meal = nodes[182]['Body']['Child Nodes']
    if (children(nodes[165]) != [166, 174] or children(nodes[166]) != [167, 169] or
            children(nodes[182]) != [183, 184] or meal[1]['Weight'] != 0):
        sys.exit('unexpected lift or meal selector')
    lift_cmd['Node Index'] = 174
    meal[1]['Node Index'] = 183
    taken = reached(doc)
    # Reuse unreachable selectors in place. Preserve their indices and
    # GUIDs so the command table and existing references stay stable.
    blunt = (165, 361, 362, 365)
    for i in blunt:
        if i in taken or nodes[i]['Node Type'] not in ('BoolSelector', 'PreviousTagSelector'):
            sys.exit('no spare selector for blunt attacks')
        nodes[i]['Node Type'] = 'SkeletalAnimation'
        nodes[i]['Body'] = nodes[266]['Body'].copy()
    poses = ('Squat_Wait_FootL', 'Squat_Move_Walk', 'Squat_Move_Run', 'Squat_Step_F',
             'Nml_LockonBattle_Wait', 'Nml_LockonBattle_Run_F', 'Nml_LockonBattle_Run_B',
             'Nml_LockonBattle_Run_L', 'Nml_LockonBattle_Run_R', 'Nml_Lockon_Step_L_St',
             'Nml_Lockon_Step_R_St', 'Nml_Lockon_Jump_B_St', 'Nml_Lockon_Jump_B_Ed',
             'Nml_Lockon_Step_F_St', 'Sword_Attack_S1', 'Sword_Attack_S2', 'Sword_Attack_S3',
             'Sword_Attack_SF', 'Sword_Attack_Dash', 'Sword_Attack_Jump_F_St', 'Sword_Attack_Jump_F_Ed',
             'Sword_Charge', 'Sword_Charge_L', 'Sword_Charge_S3',
             'Sword_Blunt_Attack_S1', 'Sword_Blunt_Attack_S2', 'Sword_Blunt_Attack_S3', 'Sword_Blunt_Attack_SF')
    choices = []
    for i, name in zip((241, 243, 374, 375, 210, 212, 215, 216, 377, 378, 384, 398, 400, 277, 266, 8, 16, 21, 24, 118, 391, 167, 169, 184, *blunt), poses):
        leaf = nodes[i]
        # Share the existing sparring swing with the first strike.
        if i == 266 and leaf['Body']['Animation'] != name:
            sys.exit('unexpected sparring clip')
        if (i in taken and i != 266) or leaf['Node Type'] != 'SkeletalAnimation':
            sys.exit(f'no spare clip for {name}')
        leaf.pop('Sync Controls', None)
        leaf.pop('Tags', None)
        for key in ('Frame Controls', 'Events'):
            leaf['Body'].pop(key, None)
        leaf['Body']['Animation'] = name
        t = 3000.0 + len(choices)
        choices.append({'Condition Min': t - 0.5, 'Condition Max': t + 0.5, 'Node Index': i})
    squat['Body']['Child Nodes'] = choices + [{'Default': cases[-1]['Default'], 'Node Index': entries[4]['Node Index']}]
    entries[4]['Node Index'] = 178
    # The same stride selector drives his legs with or without a shield.
    # Keep the rotating flip on its own full-body branch.
    for case, blend, arm, name, group in ((16, 227, 279, 'Shield_Guard_Wait', 'ArmL'),
                                          (17, 222, 308, 'Sword_Guard_Wait', 'ArmLR')):
        if (blend in taken or arm in taken or nodes[blend]['Node Type'] != 'BoneBlender' or
                nodes[arm]['Node Type'] != 'SkeletalAnimation' or nodes[blend]['Body']['Bone Group Name'] != group):
            sys.exit('no free guard blend')
        nodes[arm].pop('Sync Controls', None)
        nodes[arm]['Body'].pop('Frame Controls', None)
        nodes[arm]['Body']['Animation'] = name
        # A second blender under the standing root lets stride travel
        # through. Take both root bones from the stationary guard in this
        # same blend, leaving the stepping legs on the movement clip.
        mask = next(g for g in doc['Bone Groups'] if g['Name'] == group)
        roots = [b for b in mask['Bones'] if b['Name'] in ('Root', 'Skl_Root')]
        if len(roots) != 2:
            sys.exit('missing guard root bones')
        for bone in roots:
            bone['Unknown'] = 1.0
        body = nodes[blend]['Body']
        for key in ('Unknown 1', 'Blend Rate', 'Unknown 3', 'Unknown 4'):
            body[key] = still['Body'][key]
        body['Child Nodes'] = [arm, 178]
        root['Body']['Child Nodes'].insert(-1, {'Condition': case, 'Node Index': blend})
    # Keep the charged sword over directional steps. Share the same
    # stationary charge with the full-body hold and the upper-body layer.
    # The guard edits above freed four old menu frame controllers.
    taken = reached(doc)
    charge = (310, 166, 209, 249, 211, 213, 278, 280)
    clips = ('Sword_Charge_Wait', 'Sword_Charge_Wait_L', 'Sword_Attack_Charge', 'Sword_Attack_Charge_L',
             'Charge_Move_F', 'Charge_Move_B', 'Charge_Move_L', 'Charge_Move_R')
    for i, name in zip(charge, clips):
        if i in taken:
            sys.exit(f'no spare node for {name}')
        leaf = nodes[i]
        leaf.pop('Sync Controls', None)
        leaf['Node Type'] = 'SkeletalAnimation'
        leaf['Body'] = dict(nodes[266]['Body'], Animation=name)
        t = 3000.0 + len(choices)
        choices.append({'Condition Min': t - 0.5, 'Condition Max': t + 0.5, 'Node Index': i})
    # Two-handed attacks share the selector but have a longer wind-up.
    # The first strike picks up nine animation frames into its clip.
    heavy = (246, 262, 264, 267, 269, 293, 295, 298, 300)
    if any(i in taken or nodes[i]['Node Type'] != 'FrameController' for i in (*heavy, 309, 311)):
        sys.exit('no spare nodes for heavy attacks')
    clips = ('Charge', 'Charge_Wait', 'Attack_Charge', 'Attack_S1', 'Attack_SF',
             'Attack_Dash', 'Attack_Jump', 'Attack_Jump_Loop', 'Attack_Jump_Land')
    for i, suffix in zip(heavy, clips):
        leaf = nodes[i]
        leaf.pop('Sync Controls', None)
        leaf['Node Type'] = 'SkeletalAnimation'
        leaf['Body'] = dict(nodes[266]['Body'], Animation='Lsword_' + suffix)
        if suffix == 'Attack_S1':
            nodes[311]['Body'].update({'Start Frame': 9.0, 'End Frame': -1.0, 'Loop Flags': 0})
            leaf['Body']['Frame Controls'] = [311]
        t = 3000.0 + len(choices)
        choices.append({'Condition Min': t - 0.5, 'Condition Max': t + 0.5, 'Node Index': i})
    squat['Body']['Child Nodes'] = choices + [squat['Body']['Child Nodes'][-1]]
    # Strip translation from the spin while retaining its rotating skeleton.
    for blend, spin in ((208, 209), (231, 249)):
        if blend in taken or nodes[blend]['Node Type'] != 'BoneBlender':
            sys.exit('no free spin blend')
        nodes[blend]['Body'] = dict(holds[0]['Body'], **{'Child Nodes': [standing['Node Index'], spin]})
        next(c for c in choices if c['Node Index'] == spin)['Node Index'] = blend
    # Follow the player's yaw and travel, keeping the heavy weapon's
    # hip motion. Removing Skl_Root too flattens the swing and slam.
    nodes[309]['Node Type'] = 'BoneBlender'
    nodes[309]['Body'] = dict(holds[0]['Body'], **{'Child Nodes': [standing['Node Index'], 178]})
    root['Body']['Child Nodes'].insert(-1, {'Condition': 20, 'Node Index': 309})
    # Guard only weights the arms fully. A charge needs the whole torso.
    torso = next(g for g in doc['Bone Groups'] if g['Name'] == 'ArmLR')
    bones = [dict(b, Unknown=1.0) if b['Name'] in ('Spine_1', 'Spine_2', 'Head', 'Neck') else b.copy()
             for b in torso['Bones']]
    doc['Bone Groups'].append(dict(torso, Name='Charge', Bones=bones))
    for case, blend, arm in ((18, 224, 310), (19, 232, 166)):
        if blend in taken or nodes[blend]['Node Type'] != 'BoneBlender':
            sys.exit('no free charge blend')
        nodes[blend]['Body'] = dict(nodes[222]['Body'], **{'Bone Group Name': 'Charge', 'Child Nodes': [arm, 178]})
        root['Body']['Child Nodes'].insert(-1, {'Condition': case, 'Node Index': blend})
    # Event nodes are separate from child and frame-control links. Only
    # recycle slots with no remaining users, including inactive branches.
    arms = (9, 17, 25, 128, 168, 172)
    layers = (180, 181, 194, 196, 350, 176)
    slots = (*arms, *layers, 179, 351)
    events = {e for n in nodes.values() for e in n.get('Body', {}).get('Events', [])}
    taken = reached(doc)
    if any(i in events or i in taken or nodes[i]['Node Type'] != 'Event' for i in slots):
        sys.exit('no spare nodes for bow poses')
    # Allow some stride motion through the spine while the hands hold
    # the draw. Float_N is a tilted full-body pose without its parent.
    archery = [dict(b, Unknown=0.82) if b['Name'] == 'Spine_1' else b.copy() for b in bones]
    doc['Bone Groups'].append(dict(torso, Name='Bow', Bones=archery))
    bow = ('Move_Run_Upper', 'Lockon_Wait', 'Attack_Load', 'Attack_Charge', 'Attack_Shoot', 'Attack_Charge')
    for case, (arm, layer, name) in enumerate(zip(arms, layers, bow), 27):
        nodes[arm]['Node Type'] = 'SkeletalAnimation'
        nodes[arm]['Body'] = dict(nodes[266]['Body'], Animation='Bow_' + name)
        nodes[layer]['Node Type'] = 'BoneBlender'
        nodes[layer]['Body'] = dict(nodes[222]['Body'], **{'Bone Group Name': 'Bow', 'Child Nodes': [arm, 178]})
        root['Body']['Child Nodes'].insert(-1, {'Condition': case, 'Node Index': layer})
    # The draw lasts 24 frames. Loop only its settled end while the legs
    # keep stepping, even when the movement selector changes direction.
    nodes[179]['Node Type'] = 'FrameController'
    nodes[179]['Body'] = dict(nodes[311]['Body'], **{'Start Frame': 22.0})
    nodes[172]['Body']['Frame Controls'] = [179]
    nodes[351]['Node Type'] = 'SkeletalAnimation'
    # Bow_Move_Run_Upper drives both roots in the bow blend. At rest
    # use the standing bow pose under the usual stationary root instead.
    # Share the existing fall clip with the airborne bow's lower body.
    if nodes[248]['Body'].get('Animation') != 'Fall_Loop':
        sys.exit('missing fall clip for airborne bow')
    nodes[351]['Body'] = dict(nodes[266]['Body'], Animation='A_Pose_Bow_Wait')
    root['Body']['Child Nodes'].insert(-1, {'Condition': 33, 'Node Index': 351})
    for t, i in enumerate((248, 247, 173, 177), 3047):
        squat['Body']['Child Nodes'].insert(-1, {'Condition Min': t - 0.5, 'Condition Max': t + 0.5, 'Node Index': i})
    # Share identical face events to keep the original node count.
    reactions = ('Sword_Guard_Hit', 'Shield_Guard_Hit', 'Sword_Guard_Just',
                 'Nml_Damage_S_F', 'Sword_Guard_Break')
    for i, clip in enumerate(reactions, 343):
        if nodes[i]['Body'] != nodes[342]['Body'] or i in reached(doc):
            sys.exit('unexpected companion face event')
        for node in nodes.values():
            body = node.get('Body', {})
            if i in body.get('Events', []):
                body['Events'] = [342 if e == i else e for e in body['Events']]
        nodes[i]['Node Type'] = 'SkeletalAnimation'
        nodes[i]['Body'] = dict(nodes[266]['Body'], Animation=clip)
        t = 3051 + i - 343
        squat['Body']['Child Nodes'].insert(-1, {'Condition Min': t - .5, 'Condition Max': t + .5, 'Node Index': i})
    # Share identical event payloads before reusing their indices. Keep each
    # command's event timing and the original node count.
    shared = ((33, 131, 135, 137), (111, 125), (126, 127), (129, 130, 134, 136),
              (193, 195), (197, 198, 199, 200), (341, 348, 349))
    aliases = {i: first for first, *copies in shared for i in copies}
    if aliases.keys() & reached(doc) or any(nodes[i]['Node Type'] != 'Event' or
            nodes[i]['Body'] != nodes[first]['Body'] for i, first in aliases.items()):
        sys.exit('unexpected event layout for shield surfing')
    for node in nodes.values():
        body = node.get('Body', {})
        if 'Events' in body:
            body['Events'] = [aliases.get(e, e) for e in body['Events']]
    board = ('ON', 'ON_Ex', 'Wait', 'Go2', 'Go_Curve2_R', 'Go_Curve2_L', 'Brake',
             'Attack', 'Jump', 'Fall', 'Fall_Loop', 'Land', 'OFF', 'Stagger_Slope_0')
    for t, (i, suffix) in enumerate(zip(aliases, board), 3056):
        nodes[i]['Node Type'] = 'SkeletalAnimation'
        nodes[i]['Body'] = dict(nodes[266]['Body'], Animation='Shield_Board_' + suffix)
        squat['Body']['Child Nodes'].insert(-1, {'Condition Min': t - .5, 'Condition Max': t + .5, 'Node Index': i})

    if [n['Node Index'] for n in doc['Nodes']] != list(range(404)):
        raise ValueError('unexpected companion node layout')
    # Like the surf poses, use plain leaves with no frame controls. Each
    # animation supplies its own loop flag (waits and gaits loop, hits end).
    template = nodes[266]
    namespace = UUID(squat['GUID'])
    for t, name in EXTRA_CLIPS:
        idx = len(doc['Nodes'])
        doc['Nodes'].append({**template, 'Node Index': idx, 'GUID': str(uuid5(namespace, str(t))),
                             'Body': dict(template['Body'], Animation=name)})
        squat['Body']['Child Nodes'].insert(-1, {'Condition Min': t - .5, 'Condition Max': t + .5, 'Node Index': idx})

    return doc


def _compile_graph(raw, original, asb_tool, out):
    if zlib.crc32(original) != 0x1c2389f0 or zlib.crc32(raw(BAEV)) != 0x417be4b3:
        raise ValueError('unexpected v143 inventory animations')
    if asb_tool is None:
        from asb_edit import InventoryGraph
        graph = InventoryGraph(original)
        doc = companion_graph(graph.doc)
    else:
        sys.path.insert(0, str(asb_tool))
        from asb import ASB as AsbFile
        doc = companion_graph(AsbFile.from_binary(original).asdict())
    doc['Metadata']['Filename'] = ALIAS + '.root'
    # String defaults at offset zero used to resolve to the donor filename.
    for i in (0, 202, 220, 230, 259, 290, 319):
        doc['Nodes'][i]['Body']['Parameter']['Default Value'] = 'PouchPlayer.root'
    player = raw('Model/Player_Animation.anim.bfres.zs')
    demo = raw('Model/Player_Demo_Animation.anim.bfres.zs')
    missing = set()
    for node in doc['Nodes']:
        if node['Node Type'] != 'SkeletalAnimation' or not node['Body'].get('Animation'):
            continue
        name = node['Body']['Animation']
        key = b'\0' + name.encode() + b'\0'
        if key not in player and (node['Node Index'] >= 404 or key not in demo):
            missing.add(name)
    if missing:
        sys.exit(f'clips that aren\'t Link\'s: {sorted(missing)}')
    if asb_tool is None:
        return graph.serialize(), len(doc['Nodes'])
    with TemporaryDirectory(dir=out) as work:
        AsbFile.from_dict(doc).to_binary(work)
        edited = (Path(work) / (ALIAS + '.root.asb')).read_bytes()

    return edited, len(doc['Nodes'])


def build_romfs(romfs: Path, out: Path) -> list[str]:
    """Generate eight files in an empty directory and return their relative paths."""
    return _build(romfs, out, None)


def _build(romfs, out, asb_tool):
    import zstandard
    if out.exists() and any(out.iterdir()):
        raise ValueError('use an empty output directory')
    read = romfs_reader(romfs)
    if asb_tool is None:
        inputs = {}

        def load(name):
            inputs[name] = read(name)
            return inputs[name]

        bad = _invalid_files(load)
        if bad:
            raise ValueError('TOTK 1.4.3 requires unmodified RomFS files. Missing or incorrect: ' + ', '.join(bad))
        read = inputs.__getitem__
    dictionaries = sarc(zstandard.ZstdDecompressor().decompress(read('Pack/ZsDic.pack.zs'), max_output_size=1 << 26))
    zs = zstandard.ZstdCompressionDict(dictionaries['zs.zsdic'])
    pack_dict = zstandard.ZstdCompressionDict(dictionaries['pack.zsdic'])

    def raw(path):
        return zstandard.ZstdDecompressor(dict_data=zs).decompress(read(path), max_output_size=1 << 28)

    original = raw(ASB)
    out.mkdir(parents=True, exist_ok=True)
    edited, node_count = _compile_graph(raw, original, asb_tool, out)

    pack, growth = actor_pack(read, pack_dict)
    payloads = {alias(ASB): edited, alias(PACK): pack,
                ACTOR_INFO: clone_row(raw(ACTOR_INFO), ACTOR_INFO),
                GAME_INFO: clone_row(raw(GAME_INFO), GAME_INFO),
                ELINK: combat_effects(raw(ELINK)), SLINK: combat_sounds(raw(SLINK))}
    # Keep the donor BAEV and shooter budgets. The ASB needs per-node workspace.
    additions = {alias(ASB)[:-3]: align32(len(edited)) + 40 * node_count + 8192,
                 alias(PACK)[:-3]: align32(len(pack)) + 384, alias(BAEV)[:-3]: 8576,
                 alias(ACTOR): 8520 + align32(growth), alias(SHOOTER): 5688}
    budgets = {ACTOR_INFO: 4048544, GAME_INFO: 1013056, ELINK: 3056320, SLINK: 8463488}
    replacements = {path[:-3]: (old, align32(len(payloads[path])) + 256) for path, old in budgets.items()}
    table = zstandard.ZstdDecompressor().decompress(read(SIZES), max_output_size=1 << 25)
    payloads[SIZES] = resource_sizes(table, additions, replacements)
    frames = {alias(BAEV): read(BAEV)}
    for path, data in payloads.items():
        dictionary = None if path == SIZES else pack_dict if path == alias(PACK) else zs
        frames[path] = zstandard.ZstdCompressor(level=16, dict_data=dictionary).compress(data)
    if len({zlib.crc32(p.encode()) for p in frames}) != 8:
        raise ValueError('duplicate manifest path or CRC')
    for name, frame in frames.items():
        target = out / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(frame)
    return sorted(frames)


def main():
    if sys.argv[1:2] == ['--standalone'] and len(sys.argv) == 4:
        romfs, out = map(Path, sys.argv[2:])
        files = build_romfs(romfs, out)
        print(f'Wrote {len(files)} RomFS files to {out}')
        return
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    first, second, third, out = (Path(a).resolve() for a in sys.argv[1:])
    if (third / 'games/totk/scripts/make_mod_manifest.py').is_file():
        romfs, mng = first, third
        build_romfs(romfs, out)
    else:
        mng, romfs = first, second
        _build(romfs, out, third)
    subprocess.run([sys.executable, str(mng / 'games/totk/scripts/make_mod_manifest.py'), str(out), '--romfs', str(romfs),
                    '--version', 'v143'], check=True)
    print(f'mod written to {out}: start the game with TOTK_ROMFS_MODS={out}')


if __name__ == '__main__':
    import zstandard
    try:
        main()
    except (OSError, ValueError, KeyError, TypeError, zstandard.ZstdError) as error:
        sys.exit(f'Cannot build TOTK 1.4.3 mod: {error}')
