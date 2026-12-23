"""Check the linked SDK 20 module and its ExeFS payload before packaging."""
import argparse
import ctypes
import ctypes.util
from functools import lru_cache
from hashlib import sha256
from pathlib import Path
import json
import struct

PROFILES = ("canary", "observe", "observe-2dabb8")
MANIFEST = "lonk_exefs_manifest.json"
BSS_LIMIT = 262144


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


def init_address(elf):
    # Read defined functions from both SHT_SYMTAB and SHT_DYNSYM.
    offset, = struct.unpack_from("<Q", elf, 40)
    stride, count = struct.unpack_from("<HH", elf, 58)
    check(stride >= 64 and offset + count * stride <= len(elf), "ELF section headers")
    sections = [struct.unpack_from("<II4QII2Q", elf, offset + i*stride) for i in range(count)]
    addresses = set()
    for _, kind, _, _, start, size, link, _, _, step in sections:
        if kind not in (2, 11):
            continue
        check(link < count and sections[link][1] == 3 and step == 24 and
              size % step == 0 and start + size <= len(elf), "ELF symbol table")
        strings, length = sections[link][4:6]
        check(strings + length <= len(elf), "ELF string table")
        for pos in range(start, start + size, step):
            name, info, _, section, value, _ = struct.unpack_from("<IBBHQQ", elf, pos)
            if (info & 15 == 2 and 0 < section < count and
                    elf.startswith(b"exl_module_init\0", strings + name, strings + length)):
                addresses.add(value)
    check(len(addresses) == 1, "exl_module_init symbol")
    return addresses.pop()


def check_profile(ro, profile):
    markers = [p for p in PROFILES if b"LONK_PROFILE=" + p.encode() + b"\0" in ro]
    check(markers == [profile], "compiled profile")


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
    if profile is not None:
        check_profile(ro, profile)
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
    entries = {}
    for i in range(dyn-data_base, len(data)-15, 16):
        key, value = struct.unpack_from("<QQ", data, i)
        if key == 0:
            break
        check(key != 12 or key not in entries, "duplicate DT_INIT")
        entries[key] = value
    else:
        raise ValueError("missing DT_NULL")
    check(24 in entries or entries.get(30, 0) & 8 or entries.get(0x6ffffffb, 0) & 1, "BIND_NOW")
    init = init_address(elf)
    check(0 < init <= len(text)-4 and not init % 4 and entries.get(12) == init,
          "DT_INIT != exl_module_init")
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
    check_profile(payload(nso, 1), profile)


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
