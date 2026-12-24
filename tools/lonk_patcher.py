#!/usr/bin/env python3
"""Install Lonk modules or build resources for TOTK 1.4.3.

Run with no arguments for the desktop installer, or use --help for CLI options.
For RomFS builds install zstandard with python -m pip install zstandard==0.25.0.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path, PureWindowsPath
import stat
import struct
import sys
import tempfile
import uuid

SCRIPT = Path(__file__).resolve()
sys.path[:0] = [str(SCRIPT.parents[1] / name) for name in ('mod', 'switch', 'switch/tests')]
try:
    from verify_module import PROFILES, check_dynamic, check_thread_svcs
    from make_mod import (ACTOR_INFO, GAME_INFO, ELINK, SLINK, SIZES, ASB, BAEV, PACK,
                          BASE_SHA256, alias, build_romfs, validate_romfs_v143)
except ModuleNotFoundError as error:
    sys.exit(f'Cannot load {error.name}. Keep tools, mod and switch together.')

TITLE = 0x0100F2C0115B6000
EXEFS = ('subsdk9', 'main.npdm')
EXEFS_MANIFEST = 'lonk_exefs_manifest.json'
ACTIVE_PROFILES = ('follow-recomp', 'full-recomp')
BUILD_ID = '277178b7dba1b6d4949a84778d4abc58b31b34f5'
SHARED = tuple('romfs/' + name for name in
               (ACTOR_INFO, GAME_INFO, ELINK, SLINK, SIZES, alias(ASB), alias(BAEV), alias(PACK)))
SLOTS = tuple('exefs/' + name for name in EXEFS)
MANIFEST = 'lonk_install_manifest.json'
BUNDLES = (SCRIPT.parents[1] / 'switch/out/exefs', SCRIPT.with_name('exefs'))
RESERVED = {'CON', 'PRN', 'AUX', 'NUL', 'CONIN$', 'CONOUT$'} | {
    prefix + digit for prefix in ('COM', 'LPT') for digit in '123456789¹²³'}
RESOURCES = ('Resources only. These files do not activate Lonk. '
             'Gameplay requires an active ExeFS module.')


def check_component(name):
    if (not name or name.endswith((' ', '.')) or name.split('.')[0].rstrip().upper() in RESERVED
            or any(ord(c) < 32 or c in '/\\:*?"<>|' for c in name)):
        raise ValueError(f'Unsafe path component or reserved Windows name: {name!r}')


def reject_link(path):
    try:
        info = path.lstat()
    except FileNotFoundError:
        return
    if stat.S_ISLNK(info.st_mode) or getattr(info, 'st_file_attributes', 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT:
        raise ValueError(f'Cannot use a symlink, junction or reparse point: {path}')


def safe_path(path):
    # Check components before resolving anything. In particular, never collapse
    # ".." across a link. Reject Windows traversal even on a POSIX build host.
    if '..' in PureWindowsPath(path).parts:
        raise ValueError(f'Path traversal is unsafe: {path}')
    absolute = path.absolute()
    for part in (*reversed(absolute.parents), absolute):
        if part.name:
            check_component(part.name)
            # Only trust the exact OS aliases, and check the real ancestors too.
            if (sys.platform == 'darwin' and part != absolute
                    and str(part) in ('/var', '/tmp', '/etc') and part.is_symlink()
                    and os.readlink(part) == 'private/' + part.name):
                reject_link(Path('/private'))
                reject_link(Path('/private') / part.name)
                continue
            reject_link(part)
    return absolute


def discover_exefs():
    for folder in BUNDLES:
        safe_path(folder)
        if folder.is_dir():
            for name in EXEFS:
                reject_link(folder / name)
            if all((folder / name).is_file() for name in EXEFS):
                return folder
    return None


def unpack_lz4(block, size):
    """Decode a single bounded raw LZ4 block as stored by elf2nso."""
    pos = 0
    out = bytearray()

    def length(n):
        nonlocal pos
        if n == 15:
            while pos < len(block):
                extra = block[pos]
                pos += 1
                n += extra
                if extra != 255:
                    return n
            raise ValueError('subsdk9 has a truncated LZ4 length.')
        return n

    while pos < len(block):
        token = block[pos]
        pos += 1
        count = length(token >> 4)
        if pos + count > len(block) or len(out) + count > size:
            raise ValueError('subsdk9 has invalid LZ4 literals.')
        out.extend(block[pos:pos+count])
        pos += count
        if pos == len(block):
            if len(out) == size:
                return out
            break
        if pos + 2 > len(block):
            break
        distance, = struct.unpack_from('<H', block, pos)
        pos += 2
        count = length(token & 15) + 4
        if not 0 < distance <= len(out) or len(out) + count > size:
            raise ValueError('subsdk9 has an invalid LZ4 match.')
        # A back-reference may overlap its own output.
        start = len(out) - distance
        pattern = out[start:start+count]
        out.extend((pattern * ((count + distance - 1) // distance))[:count])
    raise ValueError('subsdk9 has a truncated LZ4 segment.')


def validate_nso(data, profile):
    if len(data) < 0x100 or data[:4] != b'NSO0':
        raise ValueError('subsdk9 requires an NSO0 header of at least 0x100 bytes.')
    version, reserved, flags = struct.unpack_from('<3I', data, 4)
    if version or reserved or flags & ~0x3f:
        raise ValueError('subsdk9 has unsupported NSO0 flags or version.')
    file_end, memory_end = 0x100, 0
    segments = []
    for i, name in enumerate(('text', 'ro', 'data')):
        offset, address, size = struct.unpack_from('<III', data, 0x10 + i*16)
        compressed = flags & (1 << i)
        stored, = struct.unpack_from('<I', data, 0x60 + i*4)
        if (not size or not stored or offset < file_end or offset + stored > len(data)
                or (not compressed and stored != size)
                or address != ((memory_end + 4095) & ~4095) or address + size > 64 << 20):
            raise ValueError(f'subsdk9 has an invalid or overlapping NSO0 {name} segment.')
        file_end, memory_end = offset + stored, address + size
        segment = data[offset:file_end]
        if compressed:
            segment = unpack_lz4(segment, size)
        if i == 0 and (len(segment) < 16 or not any(segment)):
            raise ValueError('subsdk9 has empty or truncated NSO0 text.')
        if hashlib.sha256(segment).digest() != data[0xa0+32*i:0xc0+32*i]:
            raise ValueError(f'subsdk9 has an incorrect NSO0 {name} hash.')
        segments.append(segment)
    text, ro, rw = segments
    if [p for p in PROFILES if b'LONK_PROFILE=' + p.encode() + b'\0' in ro] != [profile]:
        raise ValueError(f'subsdk9 does not match the compiled Lonk profile {profile}.')
    # elf2nso leaves (1, 1) placeholders when the name is only in rodata.
    name_offset, name_size = struct.unpack_from('<I12xI', data, 0x1c)
    text_offset, = struct.unpack_from('<I', data, 0x10)
    if (name_offset, name_size) not in ((0, 0), (1, 1)):
        if (not 256 <= name_offset < name_offset + name_size <= text_offset
                or data[name_offset:name_offset+name_size] != b'Lonk\0'):
            raise ValueError('subsdk9 has an inconsistent NSO0 module name.')
    base, = struct.unpack_from('<I', data, 0x24)
    entry, mod, sdk = struct.unpack_from('<3I', text)
    # Match the SDK 20 v1 layout emitted by the Lonk linker script.
    if (entry >> 26 != 5 or not 12 <= (entry & 0x3ffffff)*4 <= len(text)-4
            or mod != base+24 or sdk != mod+52 or len(ro) < 88
            or ro[:28] != struct.pack('<5I4s4s', 1, 24, 76, 0, 4, b'Lonk', b'MOD0')
            or struct.unpack_from('<3I', ro, 76) != (20, 5, 22)):
        raise ValueError('subsdk9 must be a Lonk SDK 20 module with a valid entry and MOD0.')
    name, end, note, last = (24+x for x in struct.unpack_from('<4i', ro, 60))
    if ((name, end) != (12, 24) or not 88 <= note < last <= len(ro) or not any(data[64:84])
            or ro[note:last] != struct.pack('<III4s', 4, 20, 3, b'GNU\0') + data[64:84]):
        raise ValueError('subsdk9 has inconsistent Lonk module name or build ID.')
    rw_base, _, bss_size = struct.unpack_from('<3I', data, 0x34)
    dyn, bss, stop, _, _, runtime, lo, hi = (mod+x for x in struct.unpack_from('<8i', ro, 28))
    if (bss_size > 256 << 10 or not rw_base == lo <= dyn < hi <= bss <= runtime <= stop-0x200
            or hi % 4096 or stop > memory_end + bss_size or dyn % 8):
        raise ValueError('subsdk9 has invalid BSS, RELRO or dynamic section bounds.')
    check_thread_svcs(text)
    entries = check_dynamic(ro, base, rw, dyn-rw_base, profile, rw_base)
    init = entries.get(12, 0)
    if not 0 < init <= len(text)-4 or init % 4:
        raise ValueError('subsdk9 has an invalid DT_INIT.')


def validate_npdm(data, profile):
    # Use the same template and semantic checks as the Switch build. Never
    # load code or permissions from the supplied ExeFS folder.
    if profile not in PROFILES:
        raise ValueError('Unknown main.npdm profile.')
    try:
        from npdm.verify import verify
        aci, aci_size, acid, acid_size = struct.unpack_from('<4I', data, 0x70)
        if (min(aci, acid) < 0x80 or aci_size < 0x40 or acid_size < 0x240
                or (aci < acid + acid_size and acid < aci + aci_size)):
            raise ValueError('invalid ACI0 or ACID section bounds')
        verify(data, observe=profile != 'canary')
    except (ImportError, FileNotFoundError) as error:
        raise ValueError('Keep switch/npdm with the installer to validate main.npdm.') from error
    except (ValueError, IndexError, struct.error) as error:
        raise ValueError(f'Invalid main.npdm for {profile}: {error}') from error


def read_exefs(folder):
    path = safe_path(folder / EXEFS_MANIFEST)
    if not path.is_file():
        raise ValueError(f'Expected {EXEFS_MANIFEST} in {folder}.')
    manifest = json.loads(path.read_text(encoding='utf-8'))
    if (not isinstance(manifest, dict)
            or set(manifest) != {'schema', 'profile', 'title_id', 'v143_build_id', 'files'}
            or manifest.get('schema') != 'lonk-exefs-v1'
            or manifest.get('profile') not in PROFILES or manifest.get('title_id') != f'{TITLE:016X}'
            or manifest.get('v143_build_id') != BUILD_ID or not isinstance(manifest.get('files'), dict)
            or set(manifest['files']) != set(EXEFS)):
        raise ValueError(f'Invalid profile, schema, title or build in {EXEFS_MANIFEST}.')
    profile = manifest['profile']
    pair = {}
    for name in EXEFS:
        path = safe_path(folder / name)
        if not path.is_file():
            raise ValueError(f'Expected an ExeFS file at {path}')
        record = manifest['files'].get(name)
        if (not isinstance(record, dict) or set(record) != {'size', 'sha256'} or type(record.get('size')) is not int
                or path.stat().st_size != record['size']):
            raise ValueError(f'{name} size does not match {EXEFS_MANIFEST}.')
        data = path.read_bytes()
        if len(data) != record['size'] or hashlib.sha256(data).hexdigest() != record.get('sha256'):
            raise ValueError(f'{name} SHA-256 or size does not match {EXEFS_MANIFEST}.')
        pair[name] = data
    validate_nso(pair['subsdk9'], profile)
    validate_npdm(pair['main.npdm'], profile)
    return profile, pair


def hashes(folder):
    result = {}

    def visit(directory):
        reject_link(directory)
        for path in directory.iterdir():
            reject_link(path)
            name = path.relative_to(folder).as_posix()
            if path.is_dir():
                visit(path)
            elif not path.is_file():
                raise ValueError(f'Unexpected file type at {path}')
            elif name != MANIFEST:
                result[name] = hashlib.sha256(path.read_bytes()).hexdigest()

    visit(folder)
    return result


def owned_install(dest):
    if not dest.exists():
        return None
    path = dest / MANIFEST
    reject_link(path)
    if dest.is_dir() and path.is_file():
        manifest = json.loads(path.read_text(encoding='utf-8'))
        if isinstance(manifest, dict) and manifest.get('game_version') == '1.4.3':
            files = manifest.get('files')
            expected = set(SHARED)
            # Recognize the previous installer only with all recorded files
            # intact, including its obsolete INI. Never create a new INI.
            legacy = 'owner' not in manifest and 'mode' in manifest and 'preset' in manifest
            if legacy:
                expected.add('lonk.ini')
            if (isinstance(files, dict) and (legacy or manifest.get('owner') == 'Lonk')
                    and (files.keys() in (expected, expected.union(SLOTS))
                         or (not legacy and files.keys() == set(SLOTS))) and hashes(dest) == files):
                return files
    raise ValueError(f'Cannot replace an unowned or modified installation at {dest}.')


def scan_mod_conflicts(mods_root: Path, mod_name='Lonk', slots=SHARED + SLOTS) -> list[Path]:
    """Find all case variants, including direct title overlays."""
    root = safe_path(mods_root)
    if not root.exists():
        return []
    tree = {}
    for name in slots:
        branch = tree
        for part in name.casefold().split('/'):
            branch = branch.setdefault(part, {})

    conflicts = []

    def scan(folder, branches):
        for child in folder.iterdir():
            branch = branches.get(child.name.casefold())
            if branch is None:
                continue
            reject_link(child)
            if branch and child.is_dir():
                scan(child, branch)
            else:
                conflicts.append(child)

    scan(root, tree)
    for child in root.iterdir():
        reject_link(child)
        if child.name.casefold() == mod_name.casefold():
            if child.name != mod_name:
                raise ValueError('An existing mod differs only in capitalization. Match its folder name.')
        elif child.is_dir():
            scan(child, tree)
    return sorted(conflicts)


def check_paths(romfs, target, exefs, mod_name):
    check_component(mod_name)
    if mod_name.casefold() in ('romfs', 'exefs'):
        raise ValueError('Choose a separate mod folder name.')
    dest = safe_path(target / mod_name)
    for source in (romfs, exefs):
        if source is None:
            continue
        source = safe_path(source)
        if source == dest or source in dest.parents or dest in source.parents:
            raise ValueError('Keep the installation separate from your input folders.')
    if romfs is not None:
        for name in ('romfs.bin', 'index.json', *BASE_SHA256, alias(ASB), alias(PACK), alias(BAEV)):
            safe_path(romfs / name)
    previous = owned_install(dest)
    resources = scan_mod_conflicts(target, mod_name, SHARED) if romfs is not None else []
    modules = scan_mod_conflicts(target, mod_name, SLOTS) if exefs is not None else []
    return previous, resources, modules


def conflict_text(paths):
    return 'Conflicting mod files:\n' + '\n'.join(str(p) for p in paths)


def install(romfs, target, exefs=None, mod_name='Lonk', resources_only=False,
            force_sibling_conflict=False, report=print, check_only=False,
            exefs_only=False, allow_downgrade=False):
    if resources_only and (exefs_only or exefs is not None):
        raise ValueError('Choose either ExeFS or resources only.')
    if allow_downgrade and not resources_only:
        raise ValueError('--allow-downgrade requires --resources-only.')
    if exefs_only:
        romfs = None
    elif romfs is None:
        raise ValueError('Provide --romfs or use --exefs-only.')
    if not resources_only and exefs is None:
        exefs = discover_exefs()
    previous, resources, modules = check_paths(romfs, target, exefs, mod_name)
    if previous:
        if resources_only and SLOTS[0] in previous and not allow_downgrade:
            raise ValueError('Removing the installed ExeFS requires --resources-only --allow-downgrade.')
        if exefs_only and SHARED[0] in previous:
            raise ValueError('This install includes RomFS. Choose a separate --mod-name or upgrade with --romfs.')
    if modules:
        raise ValueError(conflict_text(modules + resources) +
                         '\nDisable conflicting ExeFS mods. ExeFS overlaps cannot be forced.')
    if resources:
        if not force_sibling_conflict:
            raise ValueError(conflict_text(resources) +
                             '\nDisable or merge these mods, or explicitly use --force-sibling-conflict.')
        report('Warning: ' + conflict_text(resources))
    if romfs is not None and (check_only or (not resources_only and exefs is None)):
        bad = validate_romfs_v143(romfs)
        if bad:
            raise ValueError('TOTK 1.4.3 missing or incorrect:\n' + '\n'.join(bad))
    if not resources_only and exefs is None:
        raise ValueError(f'Provide --exefs with subsdk9, main.npdm and {EXEFS_MANIFEST} or use --resources-only.')
    profile, pair = (None, {}) if resources_only else read_exefs(exefs)
    summary = RESOURCES
    if profile:
        summary = f'Verified ExeFS manifest profile {profile} in {exefs}. Only install builds you trust. '
        if profile in ACTIVE_PROFILES:
            summary += 'Active gameplay requires all 8 RomFS files. '
            if exefs_only:
                summary += 'Warning: ExeFS-only skips these files. Supply them separately before launch.'
        else:
            summary += 'Diagnostic only. No RomFS required. This profile cannot activate gameplay.'
    if check_only:
        if romfs is not None:
            report('Valid TOTK 1.4.3 RomFS.')
        report(summary)
        return

    dest = target / mod_name
    target.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.lonk-', dir=target) as temp:
        stage = safe_path(Path(temp) / 'install')
        if romfs is not None:
            build_romfs(romfs, stage / 'romfs')
        for name, data in pair.items():
            path = safe_path(stage / 'exefs' / name)
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        files = hashes(stage)
        expected = set() if exefs_only else set(SHARED)
        if pair:
            expected.update(SLOTS)
        if files.keys() != expected:
            raise ValueError('Unexpected staged files.')
        manifest = {'owner': 'Lonk', 'game_version': '1.4.3', 'files': files}
        if profile:
            manifest['profile'] = profile
        with (stage / MANIFEST).open('x', encoding='utf-8') as stream:
            json.dump(manifest, stream, indent=2, sort_keys=True)
            stream.write('\n')
        if check_paths(romfs, target, exefs, mod_name) != (previous, resources, modules):
            raise ValueError('The mod folders changed during the build. Please retry.')
        backup = None
        if previous is not None:
            backup = safe_path(target.parent / f'{mod_name}-backup-{uuid.uuid4().hex}')
            dest.rename(backup)
        try:
            stage.rename(dest)
        except OSError:
            if backup:
                backup.rename(dest)
            raise
        if backup:
            report(f'Previous installation saved at {backup}')
    report(f'Installed {len(files)} files and manifest in {dest}')
    report(summary)


def desktop():
    import tkinter as tk
    from tkinter import filedialog, ttk
    from concurrent.futures import ThreadPoolExecutor

    window = tk.Tk()
    window.title('Lonk • TOTK 1.4.3')
    panel = ttk.Frame(window, padding=16)
    panel.pack(fill='both', expand=True)
    panel.columnconfigure(1, weight=1)
    fields = []
    mode = tk.StringVar(value='Full')
    force = tk.BooleanVar()
    status = tk.Text(panel, height=10, width=76, wrap='word', state='disabled')
    status.grid(row=6, column=0, columnspan=3, sticky='ew', pady=8)

    def show(message):
        status.configure(state='normal')
        status.delete('1.0', 'end')
        status.insert('end', message)
        status.configure(state='disabled')

    def browse(field):
        folder = filedialog.askdirectory()
        if folder:
            field.set(folder)

    for i, title in enumerate(('Extracted RomFS', 'Title mods folder', 'ExeFS (blank for auto)')):
        field = tk.StringVar()
        fields.append(field)
        ttk.Label(panel, text=title).grid(row=i, column=0, sticky='w')
        ttk.Entry(panel, textvariable=field).grid(row=i, column=1, sticky='ew', padx=6)
        ttk.Button(panel, text='Browse…', command=lambda f=field: browse(f)).grid(row=i, column=2)
    ttk.Label(panel, text='Install mode').grid(row=3, column=0, sticky='w')
    modes = ('Full', 'Resources only', 'ExeFS only')
    ttk.Combobox(panel, textvariable=mode, values=modes, state='readonly').grid(
        row=3, column=1, padx=6, sticky='ew')
    ttk.Checkbutton(panel, variable=force, text='Allow overlapping RomFS files in sibling mods').grid(
        row=4, column=0, columnspan=3, sticky='w')
    pool = ThreadPoolExecutor(max_workers=1)
    pending = None
    busy = False

    def run(build=False):
        nonlocal busy, pending
        if pending:
            window.after_cancel(pending)
            pending = None
        if busy:
            return
        values = [f.get().strip() for f in fields]
        resources, exefs_only = mode.get() == modes[1], mode.get() == modes[2]
        if resources:
            values[2] = ''
        if not values[1] or (not exefs_only and not values[0]):
            show('Choose a title mods folder.' if exefs_only else 'Choose the extracted RomFS and title mods folders.')
            return
        paths = tuple(Path(v).expanduser() if v else None for v in values)
        settings = dict(resources_only=resources, exefs_only=exefs_only,
                        force_sibling_conflict=force.get(), check_only=not build)
        busy = True
        for widget in inputs:
            widget.state(['disabled'])
        show('Building…' if build else 'Checking files…')

        def work():
            messages = []
            try:
                install(*paths, **settings, report=messages.append)
            except (Exception, SystemExit) as error:
                messages.append(str(error))
            return '\n'.join(messages)

        future = pool.submit(work)

        def finish():
            nonlocal busy
            if not future.done():
                window.after(100, finish)
                return
            busy = False
            for widget in inputs:
                widget.state(['!disabled'])
            show(future.result())

        finish()

    def changed(*_):
        nonlocal pending
        if pending:
            window.after_cancel(pending)
        pending = window.after(350, run)

    ttk.Button(panel, text='Build & Install', command=lambda: run(True)).grid(row=5, column=0, columnspan=3, pady=8)
    inputs = [w for w in panel.winfo_children() if isinstance(w, (ttk.Button, ttk.Entry, ttk.Checkbutton))]
    for field in (*fields, mode, force):
        field.trace_add('write', changed)
    run()
    window.mainloop()
    pool.shutdown()


def main():
    if not sys.argv[1:]:
        try:
            desktop()
        except Exception as error:
            sys.exit(f'Cannot open the desktop installer ({error}). Use --help for CLI options.')
        return
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument('--cli', action='store_true', help='run without a desktop')
    parser.add_argument('--romfs', type=Path, help='extracted RomFS (required unless --exefs-only)')
    parser.add_argument('--target', '--mods-root', type=Path, required=True, help='title mods directory')
    parser.add_argument('--mod-name', default='Lonk')
    parser.add_argument('--exefs', type=Path, help=f'folder with subsdk9, main.npdm and {EXEFS_MANIFEST} '
                        '(auto: switch/out/exefs or tools/exefs)')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--exefs-only', action='store_true', help='install ExeFS only (active profiles still need 8 RomFS files)')
    mode.add_argument('--resources-only', action='store_true', help=RESOURCES)
    parser.add_argument('--allow-downgrade', action='store_true', help='let --resources-only remove an owned ExeFS pair')
    parser.add_argument('--force-sibling-conflict', action='store_true', help='permit sibling RomFS overlaps only')
    args = vars(parser.parse_args())
    del args['cli']
    try:
        install(**args, report=lambda message: print(message, file=sys.stderr if message.startswith('Warning') else sys.stdout))
    except Exception as error:
        sys.exit(f'Installation failed for TOTK 1.4.3: {error}')


if __name__ == '__main__':
    main()
