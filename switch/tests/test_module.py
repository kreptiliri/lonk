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


def fixture(profile, flags, bss=262144, init=16, *, undefined=0, plt=0, gnu=False, reloc=1):
    # Three PT_LOADs and an ELF function symbol independent of DT_INIT.
    elf = bytearray(0x4000)
    struct.pack_into("<6s12xH12xQQ4x6H", elf, 0, b"\x7fELF\2\1", 183, 64, 256,
                     64, 56, 3, 64, 6, 0)
    struct.pack_into("<II4QII2Q", elf, 320, 0, 1, 6, 0, 0x1000, 64, 0, 0, 4, 0)
    struct.pack_into("<II4QII2Q", elf, 384, 0, 2, 0, 0, 704, 48, 3, 1, 8, 24)
    strings = b"\0exl_module_init\0"
    struct.pack_into("<II4QII2Q", elf, 448, 0, 3, 0, 0, 752, len(strings), 0, 0, 1, 0)
    struct.pack_into("<II4QII2Q", elf, 512, 0, 7, 2, 0x1060, 0x2060, 36, 0, 0, 4, 0)
    struct.pack_into("<IBBHQQ", elf, 728, 1, 0x12, 0, 1, 16, 4)
    elf[752:752+len(strings)] = strings

    nso = bytearray(256)
    struct.pack_into("<4s8xI", nso, 0, b"NSO0", flags | 0x38)
    nso[64:84] = bytes(range(20))
    text, ro, data = bytearray(64), bytearray(512), bytearray(4096)
    mod = 0x1018
    struct.pack_into("<5I", text, 0, 0x14000003, mod, mod+52, 0xd65f03c0, 0xd65f03c0)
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
        print("PASS switch-tools elf2nso conversion of three synthetic AArch64 ELF profiles")
    print("PASS three ExeFS manifests, both file hashes, sizes and compiled profile binding")


if __name__ == "__main__":
    test_payload()
    test_dynamic()
    with tempfile.TemporaryDirectory() as tmp:
        test_manifest(Path(tmp))
