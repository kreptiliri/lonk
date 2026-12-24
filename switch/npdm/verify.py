"""Prepare and validate unsigned process descriptors for the two build stages."""
import argparse
import json
from pathlib import Path
import struct

PROFILES = ("canary", "observe", "observe-2dabb8", "observe-recomp", "observe-2dabb8-recomp",
            "follow-recomp", "full-recomp")
TEMPLATE = Path(__file__).with_name("lonk_v143.json")
EXTRA = dict(svcCreateSession="0x40", svcReplyAndReceive="0x43",
             svcMapProcessMemory="0x74", svcUnmapProcessMemory="0x75")
STOCK_KAC = (0x020073B7, 0x1FFFFFCF, 0x367FFFEF, 0x40000F8F, 0x7000000F,
             0x5FFF, 0x48BFFF, 0x02007FFF, 0x2FFFF)


def require(ok, label):
    if not ok:
        raise ValueError(f"NPDM mismatch in {label}")


def template(observe=False):
    meta = json.loads(TEMPLATE.read_text())
    for field, value in dict(title_id=0x0100F2C0115B6000, program_id=0x0100F2C0115B6000,
                             main_thread_stack_size=0x100000, system_resource_size=0x1800000).items():
        require(int(meta[field], 16) == value, field)
    require(int(meta["acid_flags"], 16) == 3, "ACID flags")
    require(int(meta["filesystem_access"]["permissions"], 16) == 1 << 62, "FS")
    services = set(meta["service_access"])
    require(len(services) == len(meta["service_access"]) == 49 and not meta["service_host"]
            and {"ectx:aw", "mnpp:app", "ngc:u", "ngct:u", "notif:a"} <= services, "services")
    if observe:
        meta["kernel_capabilities"][1]["value"].update(EXTRA)
    return meta


def section(data, offset):
    start, size = struct.unpack_from("<II", data, offset)
    require(size and start + size <= len(data), "section bounds")
    return data[start:start + size]


def decode(data):
    require(data[:4] == b"META", "META")
    aci, acid = section(data, 0x70), section(data, 0x78)
    require(aci[:4] == b"ACI0" and acid[0x200:0x204] == b"ACID", "ACI0/ACID")
    require(struct.unpack_from("<I", acid, 0x204)[0] == len(acid) - 0x100, "ACID size")
    result = dict(name=data[32:48].rstrip(b"\0").decode("ascii"), flags=data[12],
                  priority=data[14], cpu=data[15], key=data[4],
                  resource=struct.unpack_from("<I", data, 20)[0],
                  version=struct.unpack_from("<I", data, 24)[0],
                  stack=struct.unpack_from("<I", data, 28)[0],
                  title=struct.unpack_from("<Q", aci, 16)[0],
                  acid_flags=struct.unpack_from("<I", acid, 0x20c)[0],
                  bounds=struct.unpack_from("<QQ", acid, 0x210))
    for block, offset, tag in ((aci, 0x20, "ACI0"), (acid, 0x220, "ACID")):
        fs, sac, kac = (section(block, offset + i) for i in (0, 8, 16))
        require(fs[:4] == b"\1\0\0\0", tag + " FS version")
        result[tag + "_fs"] = struct.unpack_from("<Q", fs, 4)[0]
        if tag == "ACI0":
            owners = section(fs, 20)
            require(len(owners) == 16 and struct.unpack_from("<I", owners)[0] == 1, "owner count")
            result["owner"] = (owners[4], struct.unpack_from("<Q", owners, 8)[0])
        services = []
        while sac:
            size = (sac[0] & 7) + 1
            require(sac[0] < 8 and len(sac) > size, tag + " service control")
            services.append(sac[1:1+size].decode("ascii"))
            sac = sac[1+size:]
        result[tag + "_services"] = sorted(services)
        result[tag + "_kac"] = tuple(v for v, in struct.iter_unpack("<I", kac))
    return result


def verify(data, observe=False):
    meta = template(observe)
    actual = decode(data)
    owner, = meta["filesystem_access"]["save_data_owner_ids"]
    expected = dict(name=meta["name"], flags=0x37, priority=44, cpu=0, key=0,
                    resource=int(meta["system_resource_size"], 16), version=0,
                    stack=int(meta["main_thread_stack_size"], 16), title=int(meta["program_id"], 16),
                    acid_flags=3, bounds=(0x0100000000010000, 0x01FFFFFFFFFFFFFF),
                    owner=(owner["accessibility"], int(owner["id"], 16)))
    # SVC groups are 24 bits each. Only observation needs session and map calls.
    groups = {}
    for svc in meta["kernel_capabilities"][1]["value"].values():
        group, bit = divmod(int(svc, 16), 24)
        groups[group] = groups.get(group, (group << 29) | 15) | (32 << bit)
    kac = STOCK_KAC[:1] + tuple(groups[k] for k in sorted(groups)) + STOCK_KAC[5:]
    if not observe:
        require(kac == STOCK_KAC, "stock SVC list")
    for tag in ("ACI0", "ACID"):
        expected[tag + "_fs"] = int(meta["filesystem_access"]["permissions"], 16)
        expected[tag + "_services"] = sorted(meta["service_access"])
        expected[tag + "_kac"] = kac
    for key, value in expected.items():
        require(actual[key] == value, key)
    return actual


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("action", choices=["prepare", "finish", "check"])
    parser.add_argument("profile", choices=PROFILES)
    parser.add_argument("path", type=Path)
    args = parser.parse_args()
    observe = args.profile != "canary"
    if args.action == "prepare":
        args.path.write_text(json.dumps(template(observe), indent=2) + "\n")
    else:
        data = bytearray(args.path.read_bytes())
        if args.action == "finish":
            # npdmtool only exposes is_retail and pool_partition. Preserve
            # stock ACID flag bit 1 on the newly generated unsigned descriptor.
            acid = struct.unpack_from("<I", data, 0x78)[0]
            require(not any(data[acid:acid+0x200]), "unsigned build output")
            require(data[acid+0x20c] in (1, 3), "ACID flags")
            data[acid+0x20c] = int(template(observe)["acid_flags"], 16)
        verify(data, observe)
        if args.action == "finish":
            args.path.write_bytes(data)
        print(f"PASS {args.profile} NPDM META, ACID, ACI0, 49 services, FS, owner and KAC")
