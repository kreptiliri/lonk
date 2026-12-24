"""Check the linked SDK 20 module and its ExeFS payload before packaging."""
import argparse
import ctypes
import ctypes.util
from functools import lru_cache
from hashlib import sha256
from pathlib import Path
import json
import struct

PROFILES = ("canary", "observe", "observe-2dabb8", "observe-recomp", "observe-2dabb8-recomp",
            "follow-recomp", "full-recomp")
MANIFEST = "lonk_exefs_manifest.json"
BSS_LIMIT = 262144
REACH_SVCS = {0x0b, 0x1e, 0x26, 0x27}


def check(ok, field):
    if not ok:
        raise ValueError(f"invalid module {field}")


@lru_cache(maxsize=1)
def lz4_decoder():
    # NSO segments are raw LZ4 blocks, without an embedded size or frame.
    lib = ctypes.CDLL(ctypes.util.find_library("lz4") or "liblz4.so.1")
    decode = lib.LZ4_decompress_safe
    decode.argtypes = [ctypes.c_char_p, ctypes.c_void_p, ctypes.c_int, ctypes.c_int]
    decode.restype = ctypes.c_int
    return decode


def payload(nso, i):
    flags, = struct.unpack_from("<I", nso, 12)
    start, _, length, _ = struct.unpack_from("<4I", nso, 16+i*16)
    packed, = struct.unpack_from("<I", nso, 0x60+i*4)
    check(256 <= start < start+packed <= len(nso), "NSO extent")
    block = bytes(nso[start:start+packed])
    if not flags & (1 << i):
        check(packed == length, "raw segment size")
        return block
    check(0 < length <= 64 << 20 and packed <= 0x7fffffff, "LZ4 size")
    buf = ctypes.create_string_buffer(length)
    check(lz4_decoder()(block, buf, packed, length) == length, "LZ4 payload")
    return buf.raw


SD_CMD_IMPORTS = {
    b"_ZN2nn2fs11MountSdCardEPKc",
    b"_ZN2nn2fs8OpenFileEPNS0_10FileHandleEPKci",
    b"_ZN2nn2fs11GetFileSizeEPlNS0_10FileHandleE",
    b"_ZN2nn2fs8ReadFileENS0_10FileHandleElPvm",
    b"_ZN2nn2fs9CloseFileENS0_10FileHandleE",
}


def elf_functions(elf, profile=None):
    # Read defined functions from both SHT_SYMTAB and SHT_DYNSYM.
    offset, = struct.unpack_from("<Q", elf, 40)
    stride, count = struct.unpack_from("<HH", elf, 58)
    check(stride >= 64 and offset + count * stride <= len(elf), "ELF section headers")
    sections = [struct.unpack_from("<II4QII2Q", elf, offset + i*stride) for i in range(count)]
    for _, kind, _, _, start, size, link, _, _, step in sections:
        if kind not in (2, 11):
            continue
        check(link < count and sections[link][1] == 3 and step == 24 and
              size % step == 0 and start + size <= len(elf), "ELF symbol table")
        strings, length = sections[link][4:6]
        check(strings + length <= len(elf), "ELF string table")
        for pos in range(start, start + size, step):
            name, info, _, section, value, length_fn = struct.unpack_from("<IBBHQQ", elf, pos)
            if kind == 11 and pos != start and not section:
                end = elf.find(b"\0", strings + name, strings + length)
                check(profile == "full-recomp" and end >= 0 and
                      bytes(elf[strings + name:end]) in SD_CMD_IMPORTS, "undefined dynamic symbol in SHT_DYNSYM")
            if info & 15 == 2 and 0 < section < count:
                end = elf.find(b"\0", strings + name, strings + length)
                check(end >= 0, "ELF function name")
                yield kind, bytes(elf[strings + name:end]), value, length_fn


def branch_target(pc, word):
    if word & 0x7c000000 == 0x14000000:  # B, BL
        bits, shift = 26, 0
    elif word & 0xff000010 == 0x54000000 or word & 0x7e000000 == 0x34000000:
        bits, shift = 19, 5  # B.cond, CBZ, CBNZ
    elif word & 0x7e000000 == 0x36000000:  # TBZ, TBNZ
        bits, shift = 14, 5
    else:
        return None
    sign = 1 << (bits - 1)
    imm = (word >> shift) & (2 * sign - 1)
    return pc + 4 * ((imm ^ sign) - sign)


def is_unconditional_terminator(word):
    return (
        word >> 26 == 5  # B
        or word & 0xfffffc1f in (0xd61f0000, 0xd65f0000)  # BR, RET
        or word & 0xfffffbff == 0xd65f0bff  # RETAA, RETAB
        or word == 0xd69f03e0  # ERET
        or word & 0xffe0001f in (0xd4200000, 0xd4400000)  # BRK, HLT
        or word >> 16 == 0  # UDF
    )


def update_reg_state(text, pc, word, regs):
    if word & 0x9f000000 == 0x90000000:  # ADRP Xd, page
        rd = word & 31
        if rd < 31:
            imm = ((word >> 5 & 0x7ffff) << 2) | (word >> 29 & 3)
            offset = (imm ^ 0x100000) - 0x100000
            regs[rd] = ("page", (pc & ~4095) + (offset << 12))
    elif word & 0x9f000000 == 0x10000000:  # ADR Xd, addr
        rd = word & 31
        if rd < 31:
            imm = ((word >> 5 & 0x7ffff) << 2) | (word >> 29 & 3)
            offset = (imm ^ 0x100000) - 0x100000
            regs[rd] = ("addr", pc + offset)
    elif word & 0xff800000 == 0x91000000:  # ADD Xd, Xn, #imm12{, lsl #12}
        rd, rn = word & 31, word >> 5 & 31
        if rd < 31:
            base = regs.get(rn)
            if base is not None:
                imm = (word >> 10 & 4095) << (12 if word & 0x00400000 else 0)
                regs[rd] = ("addr", base[1] + imm)
            else:
                regs.pop(rd, None)
    elif word & 0xffe0ffe0 == 0xaa0003e0:  # MOV Xd, Xm
        rd, rm = word & 31, word >> 16 & 31
        if rd < 31:
            if rm < 31 and rm in regs:
                regs[rd] = regs[rm]
            else:
                regs.pop(rd, None)
    elif word & 0xff000000 == 0x58000000:  # LDR Xt, #literal (64-bit)
        rt = word & 31
        if rt < 31:
            imm = word >> 5 & 0x7ffff
            lit = pc + 4 * ((imm ^ 0x40000) - 0x40000)
            if 0 <= lit <= len(text) - 8:
                regs[rt] = ("addr", struct.unpack_from("<Q", text, lit)[0])
            else:
                regs.pop(rt, None)
    elif word >> 26 == 0x25 or word & 0xfffffc1f == 0xd63f0000:  # BL, BLR
        for r in range(19):
            regs.pop(r, None)
    elif is_unconditional_terminator(word):
        regs.clear()
    elif (word == 0xd503201f  # NOP
          or branch_target(pc, word) is not None
          or word & 0xffe0001f == 0xd4000001  # SVC
          or (word & 0x3b000000 == 0x39000000 and not (word & 0x00400000))  # STR*
          or word & 0x3a400000 == 0x28000000  # STP*
          or word & 0x7f20001f == 0x6b00001f  # CMP reg
          or word & 0x7f80001f == 0x7100001f):  # CMP imm
        pass
    else:
        regs.pop(word & 31, None)


def check_thread_svcs(text):
    # The pinned svc.s uses 37 decimal (0x25). Also ban immediate 0x37.
    check(len(text) % 4 == 0, "AArch64 text alignment")
    for pc, (word,) in enumerate(struct.iter_unpack("<I", text)):
        if word in (0xd40004a1, 0xd40006e1):
            raise ValueError(f"forbidden svc #{word >> 5 & 0xffff:#x} at {pc*4:#x}")


def walk_text(text, sizes, roots, *, plt_slots=None, check_svcs=False):
    def inspect_insn(pc, regs, pending):
        word, = struct.unpack_from("<I", text, pc)
        # Check at BR so sized functions and unsized branch targets share the guard.
        if word == 0xd61f0220 and pc >= 12:  # BR X17
            adrp, ldr, add = struct.unpack_from("<3I", text, pc - 12)
            if adrp & 0x9f00001f == 0x90000010 and ldr & 0xffc003ff == 0xf9400211:
                pages = ((adrp >> 5 & 0x7ffff) << 2) | (adrp >> 29 & 3)
                page = ((pc - 12) & ~4095) + (((pages ^ 0x100000) - 0x100000) << 12)
                offset = (ldr >> 10 & 0xfff) * 8
                check(offset < 4096 and add == 0x91000210 | (offset << 10)
                      and (plt_slots or {}).get(page + offset) in SD_CMD_IMPORTS,
                      f"unverified PLT slot at {page + offset:#x}")
        if check_svcs and word & 0xffe0001f == 0xd4000001:
            svc = word >> 5 & 0xffff
            check(svc in REACH_SVCS, f"reachable svc #{svc:#x} at {pc:#x}")
        target = branch_target(pc, word)
        if target is not None:
            pending.append(target)
        elif word & 0xfffffc1f in (0xd61f0000, 0xd63f0000):  # BR, BLR
            resolved = regs.get(word >> 5 & 31)
            if resolved is not None and resolved[0] == "addr":
                pending.append(resolved[1])
        update_reg_state(text, pc, word, regs)
        return word

    pending = list(roots)
    visited = set()
    while pending:
        start = pending.pop()
        if start in visited:
            continue
        check(0 <= start <= len(text) - 4 and not start % 4, "probe branch target")
        size = sizes.get(start, 0)
        if size:
            # Cover complete function bodies (including jump-table blocks),
            # resolve separated address construction only at actual BR/BLR,
            # and follow executable fallthrough past the symbol boundary.
            check(not size % 4 and start + size <= len(text), "text function extent")
            end = start + size
            regs = {}
            for pc in range(start, end, 4):
                visited.add(pc)
                inspect_insn(pc, regs, pending)
            local = [start]
            reached = set()
            while local:
                pc = local.pop()
                if pc in reached or not (start <= pc < end):
                    continue
                reached.add(pc)
                word, = struct.unpack_from("<I", text, pc)
                target = branch_target(pc, word)
                if target is not None and start <= target < end:
                    local.append(target)
                if not is_unconditional_terminator(word):
                    if pc + 4 < end:
                        local.append(pc + 4)
                    elif end < len(text):
                        pending.append(end)
        else:
            # Follow unsized assembly stubs or mid-function entries straight through.
            pc = start
            regs = {}
            while pc not in visited:
                check(0 <= pc <= len(text) - 4 and not pc % 4, "probe branch target")
                visited.add(pc)
                word = inspect_insn(pc, regs, pending)
                if is_unconditional_terminator(word):
                    break
                pc += 4


def symtab_sizes(text, functions):
    sizes = {}
    for kind, _, start, size in functions:
        if kind == 2 and start < len(text):
            sizes[start] = max(size, sizes.get(start, 0))
    return sizes


def check_init_plt(text, functions, init):
    # DT_INIT may use allowed startup SVCs, but must never reach any PLT stub
    # (including HOST_FS imports, which are hook-reachable only).
    walk_text(text, symtab_sizes(text, functions), {init}, plt_slots=None, check_svcs=False)


def check_probe_svcs(text, functions, plt_slots=None, *, recomp=True):
    # Retained C callbacks can be reached through function pointers. The linker
    # may discard unused helpers such as lonk_mem_write in observe-only builds.
    required = {b"lonk_probe", b"lonk_probe_tick", b"lonk_mem_read", b"lonk_mem_invalidate",
                b"lonk_guest_observe_tick", b"lonk_pad_read"}
    roots = set()
    found = set()
    for kind, name, start, _ in functions:
        if kind != 2:  # SHT_SYMTAB only
            continue
        if name in required or name.startswith(b"lonk_mem_") or any(
                callback in name for callback in (b"6now_nsE", b"9log_bytesE")):
            roots.add(start)
            found.add(name)
    check(required <= found, f"missing probe symbols {sorted(required - found)}")
    walk_text(text, symtab_sizes(text, functions), roots, plt_slots=plt_slots, check_svcs=recomp)


def dynamic_symbols(ro, base, tags):
    """Yield (name, binding, visibility, section, value) from mapped ELF64 rodata."""
    def offset(tag, size):
        pos = tags.get(tag, -1) - base
        check(0 <= pos <= len(ro) - size, f"dynamic table {tag:#x}")
        return pos

    check(tags.get(11) == 24 and tags.get(10), "DT_SYMENT/DT_STRSZ")
    strings = offset(5, tags[10])
    limit = strings + tags[10]
    symbols = offset(6, 24)
    check(not any(ro[symbols:symbols+24]), "null dynamic symbol")
    counts = []
    if 4 in tags:  # SysV nchain includes the null symbol and imports.
        buckets, count = struct.unpack_from("<II", ro, offset(4, 8))
        check(buckets and count, "DT_HASH")
        offset(4, 8 + 4 * (buckets + count))
        counts.append(count)
    if 0x6ffffef5 in tags:
        start = offset(0x6ffffef5, 16)
        buckets, first, bloom, _ = struct.unpack_from("<4I", ro, start)
        table = start + 16 + 8 * bloom
        chains = table + 4 * buckets
        check(buckets and bloom and chains <= len(ro), "DT_GNU_HASH")
        # GNU chains are contiguous by bucket. Unhashed imports precede first.
        last = max(x for x, in struct.iter_unpack("<I", memoryview(ro)[table:chains]))
        count = first
        if last:
            check(last >= first, "GNU hash bucket")
            count = last
            while True:
                pos = chains + 4 * (count - first)
                check(pos + 4 <= len(ro), "GNU hash chain")
                count += 1
                if ro[pos] & 1:
                    break
        counts.append(count)
    check(counts and counts[0] and len(set(counts)) == 1, "dynamic symbol count")
    count = counts[0]
    offset(6, count * 24)
    for table, size, kind in ((7, 8, 9), (23, 2, 20)):
        length = tags.get(size, 0)
        if length:
            check(tags.get(kind) == (24 if table == 7 else 7) and length % 24 == 0,
                  "RELA format")
            start = offset(table, length)
            for pos in range(start, start + length, 24):
                check(struct.unpack_from("<I", ro, pos + 12)[0] < count, "RELA symbol index")
    for index in range(1, count):
        name, info, other, section, value = struct.unpack_from("<IBBHQ", ro, symbols + index * 24)
        end = ro.find(b"\0", strings + name, limit)
        check(end >= 0, "dynamic symbol name")
        yield bytes(ro[strings + name:end]), info >> 4, other & 3, section, value


def check_dynamic(ro, base, data, pos, profile, data_base, *, plt_slots=None):
    entries = {}
    check(0 <= pos <= len(data)-16, "dynamic offset")
    for i in range(pos, len(data)-15, 16):
        key, value = struct.unpack_from("<QQ", data, i)
        if key == 0:
            break
        check(key not in entries, f"duplicate dynamic tag {key:#x}")
        entries[key] = value
    else:
        raise ValueError("missing DT_NULL")
    allowed = SD_CMD_IMPORTS if profile == "full-recomp" else set()
    check(not {17, 18, 19, 35, 36, 37}.intersection(entries), "unexpected REL/RELR table")
    check(not {7, 8, 9}.intersection(entries) or
          (entries.get(7) and entries.get(8) and entries.get(9) == 24), "incomplete DT_RELA")
    check(entries.get(0x6ffffff9, 0) <= entries.get(8, 0) // 24, "DT_RELACOUNT")
    if allowed:
        check(entries.get(23) and entries.get(2) == 24 * len(allowed), "DT_JMPREL/DT_PLTRELSZ")
    else:
        check(not {23, 2, 20}.intersection(entries), "DT_JMPREL/DT_PLTRELSZ")
    symbols = [None] + list(dynamic_symbols(ro, base, entries))
    imports = set()
    for name, binding, visibility, section, value in symbols[1:]:
        if not section:
            check(name in allowed and name not in imports and binding == 1 and not visibility
                  and not value, f"undefined dynamic symbol {name!r}")
            imports.add(name)
    check(imports == allowed, "missing HOST_FS imports")
    # dynamic_symbols has checked the table bounds, entry sizes and indices.
    slots = set()
    for table, size in ((23, 2), (7, 8)):
        for delta in range(0, entries.get(size, 0), 24):
            target, kind, index, addend = struct.unpack_from("<QIIq", ro, entries[table] - base + delta)
            check(data_base <= target <= data_base + len(data) - 8 and not target % 8
                  and target not in slots, "relocation target")
            slots.add(target)
            if table == 23:
                check(kind == 1026 and index and not symbols[index][3] and not addend
                      and symbols[index][0] in imports, "unexpected PLT relocation")
                if plt_slots is not None:
                    plt_slots[target] = symbols[index][0]
                imports.remove(symbols[index][0])
            else:
                check(kind == 1027 and not index, "expected R_AARCH64_RELATIVE")
    check(not imports, "missing HOST_FS jump slots")
    return entries


def check_profile(ro, profile):
    markers = [p for p in PROFILES if b"LONK_PROFILE=" + p.encode() + b"\0" in ro]
    check(len(markers) == 1 and profile in (None, markers[0]), "compiled profile")
    return markers[0]


def verify(elf, nso, profile=None):
    check(elf[:6] == b"\x7fELF\x02\x01" and struct.unpack_from("<H", elf, 18)[0] == 183, "ELF")
    check(nso[:4] == b"NSO0" and len(nso) >= 256, "NSO")
    phoff, = struct.unpack_from("<Q", elf, 32)
    stride, count = struct.unpack_from("<HH", elf, 54)
    headers = [struct.unpack_from("<II6Q", elf, phoff + i*stride) for i in range(count)]
    loads = [ph for ph in headers if ph[0] == 1]
    check([ph[1] for ph in loads] == [5, 4, 6], "PT_LOAD permissions")
    segments = []
    for i, (_, _, offset, addr, _, size, memsize, _) in enumerate(loads):
        _, dest, length, extra = struct.unpack_from("<4I", nso, 16+i*16)
        check((dest, length) == (addr, size) and not addr % 4096, "NSO addresses")
        check(offset + size <= len(elf), "ELF extent")
        if i == 2:
            check(extra == memsize - size and extra <= BSS_LIMIT, "NSO BSS")
        segment = elf[offset:offset+size]
        check(payload(nso, i) == segment, "NSO segment payload")
        check(sha256(segment).digest() == nso[0xa0+32*i:0xc0+32*i], "NSO segment hash")
        segments.append(segment)
    text, ro, data = segments
    profile = check_profile(ro, profile)
    check_thread_svcs(text)
    base, data_base = loads[1][3], loads[2][3]
    entry, mod, sdk = struct.unpack_from("<3I", text)
    check(loads[0][3] == 0 and entry >> 26 == 5 and 12 <= (entry & 0x3ffffff)*4 < len(text), "entry")
    check(struct.unpack_from("<3I", ro) == (1, mod-base, sdk-base), "v1 offsets")
    check(base+24 == mod and sdk == mod+52 and ro[24:28] == b"MOD0", "extended MOD0")
    check(struct.unpack_from("<3I", ro, sdk-base) == (20, 5, 22), "SDK version")
    dyn, bss, end, _, _, runtime, lo, hi, name, name_end, note, note_end = (
        mod+x for x in struct.unpack_from("<12i", ro, 28))
    check(data_base == lo < hi <= bss and hi % 4096 == 0, "RELRO")
    check(data_base <= dyn < hi and bss <= runtime <= end-0x200 and
          end <= data_base + loads[2][6], "dynamic and loader storage")
    check(ro[name-base:name_end-base] == struct.pack("<II4s", 0, 4, b"Lonk"), "name")
    check(ro[note-base:note_end-base] == struct.pack("<III4s", 4, 20, 3, b"GNU\0") +
          nso[64:84] and any(nso[64:84]), "GNU build ID")
    plt_slots = {}
    entries = check_dynamic(ro, base, data, dyn-data_base, profile, data_base, plt_slots=plt_slots)
    check(24 in entries or entries.get(30, 0) & 8 or entries.get(0x6ffffffb, 0) & 1, "BIND_NOW")
    functions = list(elf_functions(elf, profile))
    addresses = {addr for _, name, addr, _ in functions if name == b"exl_module_init"}
    check(len(addresses) == 1, "exl_module_init symbol")
    init = addresses.pop()
    check(0 < init <= len(text)-4 and not init % 4 and entries.get(12) == init,
          "DT_INIT != exl_module_init")
    check_init_plt(text, functions, init)
    if profile != "canary":
        check_probe_svcs(text, functions, plt_slots, recomp=profile.endswith("-recomp"))
    return loads[2][6] - loads[2][5]


def manifest(directory, profile):
    check(profile in PROFILES, "profile")
    files = {}
    for name in ("subsdk9", "main.npdm"):
        data = (directory / name).read_bytes()
        check(data, name)
        files[name] = {"sha256": sha256(data).hexdigest(), "size": len(data)}
    return {"schema": "lonk-exefs-v1", "profile": profile, "title_id": "0100F2C0115B6000",
            "v143_build_id": "277178b7dba1b6d4949a84778d4abc58b31b34f5", "files": files}


def check_manifest(directory, profile):
    actual = json.loads((directory / MANIFEST).read_text())
    check(actual == manifest(directory, profile), "ExeFS manifest")
    nso = (directory / "subsdk9").read_bytes()
    check(nso[:4] == b"NSO0" and len(nso) >= 256, "NSO")
    ro = payload(nso, 1)
    check_profile(ro, profile)
    base, = struct.unpack_from("<I", nso, 0x24)
    data_base, = struct.unpack_from("<I", nso, 0x34)
    text = payload(nso, 0)
    check_thread_svcs(text)
    mod, = struct.unpack_from("<I", text, 4)
    check(mod == base + 24 and ro[24:28] == b"MOD0", "extended MOD0")
    dyn, = struct.unpack_from("<i", ro, 28)
    check_dynamic(ro, base, payload(nso, 2), mod + dyn - data_base, profile, data_base)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("elf", type=Path, nargs="?")
    parser.add_argument("nso", type=Path, nargs="?")
    parser.add_argument("--profile", choices=PROFILES)
    actions = parser.add_mutually_exclusive_group()
    actions.add_argument("--write-manifest", action="store_true")
    actions.add_argument("--check-manifest", type=Path)
    args = parser.parse_args()
    if args.check_manifest:
        if not args.profile or args.elf or args.nso:
            parser.error("--check-manifest requires a profile and directory only")
        check_manifest(args.check_manifest, args.profile)
        print(f"PASS {args.profile} ExeFS manifest, SHA-256 and sizes")
    else:
        if not args.elf or not args.nso:
            parser.error("expected ELF and NSO paths")
        bss = verify(args.elf.read_bytes(), args.nso.read_bytes(), args.profile)
        print(f"PASS AArch64 ELF/NSO payloads, BSS {bss} bytes, SDK 20.5.22, MOD0, RELRO, "
              "BIND_NOW and DT_INIT == exl_module_init")
        if args.write_manifest:
            if not args.profile or args.nso.name != "subsdk9":
                parser.error("--write-manifest requires a profile and subsdk9")
            directory = args.nso.parent
            (directory / MANIFEST).write_text(json.dumps(manifest(directory, args.profile), indent=2) + "\n")
            check_manifest(directory, args.profile)
