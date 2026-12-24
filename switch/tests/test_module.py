"""Build synthetic AArch64 module pairs and exercise the production verifier."""
import ctypes
import ctypes.util
from hashlib import sha256
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

import verify_module as module


def compressed(raw):
    lib = ctypes.CDLL(ctypes.util.find_library("lz4") or "liblz4.so.1")
    buf = ctypes.create_string_buffer(lib.LZ4_compressBound(len(raw)))
    n = lib.LZ4_compress_default(bytes(raw), buf, len(raw), len(buf))
    assert n > 0
    return buf.raw[:n]


def svc(imm):
    return 0xd4000001 | imm << 5


def fixture(profile, flags, bss=262144, init=16, *, undefined=0, plt=0, gnu=False, reloc=1,
            instructions=None):
    # Three PT_LOADs and an ELF function symbol independent of DT_INIT.
    elf = bytearray(0x4000)
    struct.pack_into("<6s12xH12xQQ4x6H", elf, 0, b"\x7fELF\2\1", 183, 64, 256,
                     64, 56, 3, 64, 6, 0)
    text = bytearray(160)
    symbols = [(b"exl_module_init", 16, 4), (b"exl_main", 20, 12),
               (b"lonk_probe", 32, 8), (b"lonk_probe_tick", 40, 8),
               (b"lonk_mem_read", 48, 8), (b"lonk_mem_write", 56, 8),
               (b"lonk_mem_invalidate", 64, 8), (b"lonk_guest_observe_tick", 72, 8),
               (b"lonk_pad_read", 80, 8), (b"svcQueryMemory", 112, 0)]
    strings = bytearray(b"\0")
    for i, (name, address, length) in enumerate(symbols, 1):
        struct.pack_into("<IBBHQQ", elf, 1024+i*24, len(strings), 0x12, 0, 1, address, length)
        strings.extend(name + b"\0")
    struct.pack_into("<II4QII2Q", elf, 320, 0, 1, 6, 0, 0x1000, len(text), 0, 0, 4, 0)
    struct.pack_into("<II4QII2Q", elf, 384, 0, 2, 0, 0, 1024, (1+len(symbols))*24, 3, 1, 8, 24)
    struct.pack_into("<II4QII2Q", elf, 448, 0, 3, 0, 0, 1536, len(strings), 0, 0, 1, 0)
    struct.pack_into("<II4QII2Q", elf, 512, 0, 7, 2, 0x1060, 0x2060, 36, 0, 0, 4, 0)
    elf[1536:1536+len(strings)] = strings

    nso = bytearray(256)
    struct.pack_into("<4s8xI", nso, 0, b"NSO0", flags | 0x38)
    nso[64:84] = bytes(range(20))
    ro, data = bytearray(512), bytearray(4096)
    mod = 0x1018
    ret = 0xd65f03c0
    struct.pack_into("<4I", text, 0, 0x14000003, mod, mod+52, ret)
    # DT_INIT -> exl_main -> unsized svcQueryMemory. Probe -> tick -> debug.
    struct.pack_into("<4I", text, 16, 0x14000001, 0x94000017, svc(0x29), ret)
    struct.pack_into("<4I", text, 32, 0x94000002, ret, 0x9400000e, ret)
    for off in range(48, 88, 8):
        struct.pack_into("<2I", text, off, 0xd503201f, ret)
    struct.pack_into("<3I", text, 96, svc(0x1e), svc(0x27), ret)
    struct.pack_into("<3I", text, 112, 0xd503201f, svc(6), ret)
    for off, word in (instructions or {}).items():
        struct.pack_into("<I", text, off, word)
    struct.pack_into("<5I4s4s", ro, 0, 1, 24, 76, 0, 4, b"Lonk", b"MOD0")
    targets = (0x2000, 0x3000, 0x3000+bss, mod, mod, 0x3000, 0x2000, 0x3000,
               0x100c, 0x1018, 0x1060, 0x1084)
    struct.pack_into("<12i3I", ro, 28, *(x-mod for x in targets), 20, 5, 22)
    struct.pack_into("<III4s20s", ro, 96, 4, 20, 3, b"GNU\0", nso[64:84])
    marker = f"LONK_PROFILE={profile}".encode()
    ro[144:144+len(marker)] = marker
    names = b"\0_ZN2nn2ro6detail35g_LookupGlobalManualFunctionPointerE\0"
    ro[320:320+len(names)] = names
    struct.pack_into("<II4QII2Q", elf, 576, 0, 11, 2, 0x1100, 0x2100, 48, 3, 1, 8, 24)
    struct.pack_into("<IBBHQQ", ro, 280, 1, undefined or 0x11, 0, 0 if undefined else 1, 16, 4)
    if gnu:
        struct.pack_into("<4IQII", ro, 192, 1, 1, 1, 5, 0, 1, 1)
    else:
        struct.pack_into("<5I", ro, 192, 1, 2, 1, 0, 0)
    struct.pack_into("<QQq", ro, 384, 0x2200, (reloc << 32) | 1025, 0)
    tags = {12: init, 24: 0, 6: 0x1100, 11: 24, 5: 0x1140, 10: len(names),
            (0x6ffffef5 if gnu else 4): 0x10c0, 7: 0x1180, 8: 24, 9: 24}
    if plt:
        tags[plt] = 24
    for i, item in enumerate(tags.items()):
        struct.pack_into("<QQ", data, i*16, *item)
    for i, segment in enumerate((text, ro, data)):
        offset, addr = (i+1)*4096, i*4096
        size, extra = len(segment), bss if i == 2 else 0
        struct.pack_into("<II6Q", elf, 64+i*56, 1, (5, 4, 6)[i], offset, addr, addr,
                         size, size+extra, 4096)
        elf[offset:offset+size] = segment
        block = compressed(segment) if flags & (1 << i) else segment
        struct.pack_into("<4I", nso, 16+i*16, len(nso), addr, size, extra)
        struct.pack_into("<I", nso, 0x60+i*4, len(block))
        nso[0xa0+i*32:0xc0+i*32] = sha256(segment).digest()
        nso.extend(block)
    return bytes(elf), bytes(nso)


def refused(reason, fn, *args):
    try:
        fn(*args)
    except ValueError as exc:
        assert reason in str(exc), exc
    else:
        raise AssertionError(f"accepted invalid {reason}")


def test_payload():
    for flags in range(8):
        elf, nso = fixture("canary", flags)
        assert module.verify(elf, nso, "canary") == 262144
        for i in range(3):
            start, = struct.unpack_from("<I", nso, 16+i*16)
            packed, = struct.unpack_from("<I", nso, 0x60+i*4)
            bad = bytearray(nso)
            # A literal byte changes while the header hashes remain untouched.
            bad[start+packed-1] ^= 1
            refused("segment payload", module.verify, elf, bad)
    refused("NSO BSS", module.verify, *fixture("canary", 7, bss=262145))
    refused("DT_INIT", module.verify, *fixture("canary", 7, init=12))
    refused("symbol", module.verify, elf.replace(b"exl_module_init", b"exl_module_fini"), nso)
    bad = bytearray(nso)
    struct.pack_into("<I", bad, 0x60, 1)
    refused("LZ4 payload", module.verify, elf, bad)
    print("PASS raw/LZ4 NSO payloads, 24 corruptions, malformed LZ4, linked BSS and exact DT_INIT")


def test_dynamic():
    for gnu in (False, True):
        elf, nso = fixture("canary", 7, gnu=gnu)
        module.verify(elf, nso)
        bad = bytearray(elf)
        # Point just the section at an independent undefined symbol.
        bad[800:848] = elf[0x2100:0x2130]
        struct.pack_into("<H", bad, 800+24+6, 0)
        struct.pack_into("<Q", bad, 576+24, 800)
        refused("SHT_DYNSYM", module.verify, bad, nso)
        for binding in (0x11, 0x21):
            refused("LookupGlobalManualFunctionPointer", module.verify,
                    *fixture("canary", 7, undefined=binding, gnu=gnu))
        refused("RELA symbol index", module.verify, *fixture("canary", 7, reloc=2, gnu=gnu))
        for tag in (23, 2):
            refused("DT_JMPREL", module.verify, *fixture("canary", 7, plt=tag, gnu=gnu))
    print("PASS SysV/GNU dynamic symbols, strong/weak import, RELA and PLT guards")


def test_svcs():
    for profile in module.PROFILES:
        for imm in (0x25, 0x37):
            for off in (32, 144):
                refused(f"svc #{imm:#x}", module.verify,
                        *fixture(profile, 7, instructions={off: svc(imm)}), profile)
        if not profile.endswith("-recomp"):
            module.verify(*fixture(profile, 0, instructions={48: svc(6)}), profile)
            continue
        elf, nso = fixture(profile, 7, instructions={48: svc(0x0b), 56: svc(0x26)})
        module.verify(elf, nso, profile)
        refused("missing probe symbols", module.verify, elf.replace(b"lonk_probe\0", b"lost_probe\0"), nso)
        for off in (32, 36, 40, 48, 56, 64, 72, 80, 100):
            refused("reachable svc #0x6", module.verify, *fixture(profile, 7, instructions={off: svc(6)}))
        refused("reachable svc #0x29", module.verify, *fixture(profile, 0, instructions={40: svc(0x29)}))
        # Materializing an init-only wrapper's address without branching must pass.
        module.verify(*fixture(profile, 0, instructions={48: 0x10000200}), profile)
        module.verify(*fixture(profile, 0, instructions={
            48: 0x14000014, 128: 0x90000000, 132: 0x9101c000, 136: 0xd65f03c0,
        }), profile)
        # Indirect BR/BLR via ADR, separated ADRP+NOP+ADD, and 64-bit literal load must fail.
        for code in (
            {48: 0x10000200, 52: 0xd61f0000},  # ADR x0, 112; BR x0
            {48: 0x14000014, 128: 0x90000000, 132: 0xd503201f, 136: 0x9101c000,
             140: 0xd61f0000},  # B 128 -> ADRP x0; NOP; ADD x0, #112; BR x0
            {48: 0x14000014, 128: 0x58000060, 132: 0xd63f0000, 136: 0xd65f03c0,
             140: 112, 144: 0},  # B 128 -> LDR x0, #lit(112); BLR x0
            {84: 0xd503201f, 88: svc(6), 92: 0xd65f03c0},  # fallthrough past sized lonk_pad_read
        ):
            refused("reachable svc #0x6", module.verify, *fixture(profile, 0, instructions=code))
        # Forward jump from callback to an anonymous stub, then branch
        # backward to the DT_INIT-only wrapper. Include both branch senses.
        for opcode in (0x14000000, 0x94000000, 0x54000001, 0x34000000, 0xb5000000,
                       0x36000000, 0x37000000):
            shift = 0 if opcode in (0x14000000, 0x94000000) else 5
            code = {48: opcode | (20 << shift), 128: 0x17fffffc}
            refused("reachable svc #0x6", module.verify, *fixture(profile, 0, instructions=code))
    print("PASS global thread SVC ban, recomp probe and callback branches, allowed SVCs and DT_INIT isolation")


def test_manifest(directory):
    script = Path(module.__file__)
    path = directory / module.MANIFEST
    for profile in module.PROFILES:
        elf, nso = fixture(profile, 7)
        files = {"subsdk9": nso, "main.npdm": b"META fixture"}
        for name, data in files.items():
            (directory / name).write_bytes(data)
        if shutil.which("npdmtool"):
            verify = script.parents[1] / "npdm/verify.py"
            config = directory / "config.json"
            npdm = directory / "main.npdm"
            subprocess.check_call([sys.executable, verify, "prepare", profile, config])
            subprocess.check_call(["npdmtool", config, npdm])
            subprocess.check_output([sys.executable, verify, "finish", profile, npdm])
            files["main.npdm"] = npdm.read_bytes()
        (directory / "module.elf").write_bytes(elf)
        if shutil.which("elf2nso"):
            subprocess.check_call(["elf2nso", directory / "module.elf", directory / "subsdk9"])
            nso = files["subsdk9"] = (directory / "subsdk9").read_bytes()
        subprocess.check_output([sys.executable, script, directory / "module.elf", directory / "subsdk9",
                                 "--profile", profile, "--write-manifest"])
        subprocess.check_output([sys.executable, script, "--profile", profile, "--check-manifest", directory])
        manifest = json.loads(path.read_text())
        assert manifest == {"schema": "lonk-exefs-v1", "profile": profile,
                            "title_id": "0100F2C0115B6000",
                            "v143_build_id": "277178b7dba1b6d4949a84778d4abc58b31b34f5",
                            "files": {k: {"sha256": sha256(v).hexdigest(), "size": len(v)}
                                      for k, v in files.items()}}
        for name, data in files.items():
            (directory / name).write_bytes(data[:-1] + bytes([data[-1] ^ 1]))
            refused("manifest", module.check_manifest, directory, profile)
            (directory / name).write_bytes(data)
        # A fresh manifest must not legitimize an imported symbol in a packed NSO.
        _, imported = fixture(profile, 7, undefined=0x11)
        (directory / "subsdk9").write_bytes(imported)
        path.write_text(json.dumps(module.manifest(directory, profile)))
        refused("undefined dynamic symbol", module.check_manifest, directory, profile)
        (directory / "subsdk9").write_bytes(nso)
        path.write_text(json.dumps(manifest))
        other = "observe" if profile != "observe" else "observe-2dabb8"
        refused("manifest", module.check_manifest, directory, other)
        manifest["profile"] = other
        path.write_text(json.dumps(manifest))
        refused("compiled profile", module.check_manifest, directory, other)
        refused("compiled profile", module.verify, elf, nso, other)
    if shutil.which("elf2nso"):
        print("PASS switch-tools elf2nso conversion of five synthetic AArch64 ELF profiles")
    print("PASS five ExeFS manifests, both file hashes, sizes and compiled profile binding")


if __name__ == "__main__":
    test_payload()
    test_dynamic()
    test_svcs()
    with tempfile.TemporaryDirectory() as tmp:
        test_manifest(Path(tmp))
