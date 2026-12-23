# SPDX-License-Identifier: MIT
"""Donor-relative ASB 0x417 editor for the v143 inventory graph.

Only the layouts used by this donor are supported. Decode the fields edited by
companion_graph, retaining unedited scalar fields (including event hashes) from
the input. Rebuild every variable-length table and relocate its references.
All offsets are absolute except strings, which are relative to the final pool.
"""
import struct
from uuid import UUID


# Type ID and number of 32-bit words before the six connection ranges.
LAYOUT = {
    'FloatSelector': (1, 5), 'StringSelector': (2, 5), 'SkeletalAnimation': (3, 8),
    'OneDimensionalBlender': (6, 3), 'Sequential': (7, 6), 'IntSelector': (8, 5),
    'Simultaneous': (9, 1), 'Event': (10, 1), 'MaterialAnimation': (11, 5),
    'FrameController': (12, 30), 'DummyAnimation': (13, 4), 'RandomSelector': (14, 6),
    'PreviousTagSelector': (16, 1), 'InitialFrame': (19, 13), 'BoneBlender': (20, 7),
    'BoolSelector': (21, 5),
}
TYPES = {code: name for name, (code, _) in LAYOUT.items()}
PARAMETERS = {'FloatSelector': 'float', 'StringSelector': 'string', 'IntSelector': 'int',
              'BoolSelector': 'bool', 'OneDimensionalBlender': 'float'}
BLEND_FIELDS = ('Bone Group Name', 'Unknown 1', 'Blend Rate', 'Unknown 3', 'Unknown 4')
HEADER = 108
COMMAND = 48
NODE = 36


def pack(*values):
    return struct.pack(f'<{len(values)}I', *values)


def bits(value):
    return struct.unpack('<I', struct.pack('<f', value))[0]


def number(word):
    return struct.unpack('<f', pack(word))[0]


class InventoryGraph:
    def __init__(self, data):
        self.data = data
        h = self.header = self.words(0, 27)
        if (data[:4] != b'ASB ' or h[1] != 0x417 or h[3:7] != (12, 404, 48, 3)
                or h[9] + h[20] != len(data) or h[12] != HEADER + COMMAND*h[3] + NODE*h[4]):
            raise ValueError('Expected the v143 inventory ASB 0x417')
        commands = []
        for i in range(h[3]):
            record = self.words(HEADER + COMMAND*i, 12)
            commands.append({'Name': self.string(record[0]), 'Fields': record[1:-1],
                             'Node Index': record[-1]})
        groups = []
        for i in range(h[19]):
            start, name, count, default = self.words(h[18] + i*16, 4)
            bones = []
            for j in range(count):
                bone, weight = self.words(start + j*8, 2)
                bones.append({'Name': self.string(bone), 'Unknown': number(weight)})
            groups.append({'Name': self.string(name), 'Unknown': default, 'Bones': bones})

        # Six count/base pairs and six value offsets, interleaved. Only the
        # first four types are populated here. No external blackboard files.
        self.bb_layout = self.words(h[8], 12)
        bb = {}
        names = h[8] + 48
        values = names + 4 * sum(x & 0xffff for x in self.bb_layout[::2])
        for i, kind in enumerate(('string', 'int', 'float', 'bool')):
            span, offset = self.bb_layout[2*i:2*i+2]
            entries = bb[kind] = []
            for j in range(span & 0xffff):
                key = self.word(names + 4*((span >> 16) + j))
                value = self.word(values + offset + j*4)
                if kind == 'string':
                    value = self.string(value)
                elif kind == 'float':
                    value = number(value)
                entries.append({'Name': self.string(key), 'Init Value': value})
        self.doc = {'Metadata': {'Filename': self.string(h[2])}, 'Commands': commands,
                    'Blackboard': bb, 'Bone Groups': groups, 'Valid Tags': self.tags(h[16]),
                    'Nodes': [self.node(i) for i in range(h[4])]}

    def words(self, pos, count):
        if pos < 0 or count < 0 or pos + 4*count > len(self.data):
            raise ValueError('ASB word range outside the inventory graph')
        return struct.unpack_from(f'<{count}I', self.data, pos)

    def word(self, pos):
        return self.words(pos, 1)[0]

    def string(self, offset):
        if not 0 <= offset < self.header[20]:
            raise ValueError('ASB string offset outside the string pool')
        start = self.header[9] + offset
        return self.data[start:self.data.index(0, start)].decode()

    def tags(self, pos):
        if pos in (0, 0xffffffff):
            return ()
        return tuple(self.string(x) for x in self.words(pos + 4, self.word(pos)))

    def event(self, index):
        # Compare event contents independently of their storage addresses.
        pos = self.word(self.header[12] + 4*index)
        triggers, holds = self.words(pos, 2)
        pos += 8
        tracks = []
        for i in range(triggers + holds):
            size = 6 + (i >= triggers)
            name, flags, table, length, *timing = self.words(pos, size)
            pos += 4*size
            args = []
            for ref in self.words(table + 4, self.word(table)):
                kind, address = ref >> 28, ref & 0x0fffffff
                control, value = self.words(address, 2)
                args.append((kind, control, self.string(value) if kind == 4 else value))
            tracks.append((self.string(name), flags, length, timing, args))
        return triggers, holds, tracks

    def child(self, kind, pos, last):
        if kind == 'PreviousTagSelector':
            return {'Tags': self.tags(self.word(pos)), 'Node Index': self.word(pos + 4)}
        if kind == 'BoolSelector':
            return {'Condition False' if last else 'Condition True': self.word(pos)}
        if kind in ('FloatSelector', 'OneDimensionalBlender'):
            _, low, _, high, index = self.words(pos, 5)
            if last and kind == 'FloatSelector':
                return {'Default': self.string(low), 'Node Index': index}
            return {'Condition Min': number(low), 'Condition Max': number(high), 'Node Index': index}
        if kind in ('StringSelector', 'IntSelector', 'RandomSelector'):
            _, value, index = self.words(pos, 3)
            if kind == 'RandomSelector':
                return {'Weight': number(value), 'Node Index': index}
            return {'Default' if last else 'Condition': self.string(value) if kind == 'StringSelector' else value,
                    'Node Index': index}
        return self.word(pos)

    def node(self, i):
        h = self.header
        pos = HEADER + COMMAND*h[3] + NODE*i
        flags, tags, start, reserved, sync_index = self.words(pos, 5)
        kind = TYPES[flags & 0xffff]
        body = {}
        node = {'Node Index': i, 'Node Type': kind, 'Body': body, 'Flags': flags >> 24,
                'GUID': str(UUID(bytes_le=self.data[pos+20:pos+36]))}
        if tags:
            node['Tags'] = self.tags(tags)
        if flags & 0xff0000:
            sync = self.word(h[15] + sync_index*4)
            mode, address, *guid = self.words(h[14] + sync*24, 6)
            node['Sync Controls'] = (mode, guid, self.words(address, 3))
        count = LAYOUT[kind][1]
        fields = self.words(start, count)
        if kind in PARAMETERS:
            param = {'Blackboard Index': fields[0] & 0xffff, 'Type': PARAMETERS[kind],
                     'Select Flag': 'SelectOnUpdate' if fields[0] & (1 << 28) else 'NoSelectOnUpdate'}
            if kind == 'StringSelector':
                param['Default Value'] = self.string(fields[1])
            elif fields[1]:
                param['Default Value'] = number(fields[1])
            body.update(Parameter=param, Settings=fields[2:])
            if kind != 'OneDimensionalBlender':
                body['Is Sync'] = bool(fields[3])
        elif kind in ('SkeletalAnimation', 'MaterialAnimation'):
            index = 1 if kind == 'SkeletalAnimation' else 2
            body.update(Animation=self.string(fields[index]), Settings=fields[index+1:])
        elif kind == 'BoneBlender':
            body.update(zip(BLEND_FIELDS, (self.string(fields[1]), fields[2], number(fields[4]), *fields[5:])))
        elif kind == 'FrameController':
            body.update({'Animation Rate': number(fields[1]), 'Start Frame': number(fields[3]),
                         'End Frame': number(fields[5]), 'Loop Flags': fields[6],
                         'Loop Num': struct.unpack('<i', pack(fields[12]))[0], 'Settings': fields[7:]})
        elif kind == 'InitialFrame':
            body.update(Tags=self.tags(fields[1]), Settings=fields)
        elif kind == 'Event':
            body['Event'] = self.event(fields[0])
        else:
            body['Settings'] = fields

        pos = start + 4*count
        counts = self.data[pos:pos+12:2]
        if reserved or pos + 12 > len(self.data) or any(counts[j] for j in (0, 1, 3)):
            raise ValueError('Unsupported inventory connections')
        refs = self.words(pos + 12, sum(counts))
        children, events, frames = counts[2], counts[4], counts[5]
        if children:
            body['Child Nodes'] = [self.child(kind, ref, j == children-1)
                                   for j, ref in enumerate(refs[:children])]
        if events:
            body['Events'] = [self.word(p) for p in refs[children:children+events]]
        if frames:
            body['Frame Controls'] = [self.word(p) for p in refs[-frames:]]
        return node

    def serialize(self):
        return _Writer(self).build()


class _Writer:
    def __init__(self, source):
        self.source = source
        self.doc = source.doc
        self.out = bytearray(HEADER)
        self.pool = bytearray()
        self.strings = {}
        self.tag_refs = {}

    def string(self, name):
        if name not in self.strings:
            self.strings[name] = len(self.pool)
            self.pool.extend(name.encode() + b'\0')
        return self.strings[name]

    def tag_ref(self, pos, tags):
        if tags:
            for name in tags:
                self.string(name)
            self.tag_refs.setdefault(tags, []).append(pos)

    def put(self, *values):
        self.out.extend(pack(*values))

    def patch(self, pos, *values):
        struct.pack_into(f'<{len(values)}I', self.out, pos, *values)

    def prefix(self, kind, body, event_index):
        settings = body.get('Settings', ())
        if kind in PARAMETERS:
            param = body['Parameter']
            flags = 0x80000000 | param['Blackboard Index']
            if param['Select Flag'] == 'SelectOnUpdate':
                flags |= 1 << 28
            default = (self.string(param['Default Value']) if kind == 'StringSelector'
                       else bits(param.get('Default Value', 0)))
            self.put(flags, default, *settings)
            if kind != 'OneDimensionalBlender':
                self.patch(len(self.out) - 8, body['Is Sync'])
        elif kind in ('SkeletalAnimation', 'MaterialAnimation'):
            if kind == 'MaterialAnimation':
                self.put(0)
            self.put(0, self.string(body['Animation']), *settings)
        elif kind == 'BoneBlender':
            name, mode, rate, a, b = (body[key] for key in BLEND_FIELDS)
            self.put(0, self.string(name), mode, 0, bits(rate), a, b)
        elif kind == 'FrameController':
            self.put(0, bits(body['Animation Rate']), 0, bits(body['Start Frame']), 0,
                     bits(body['End Frame']), body['Loop Flags'], *settings[:5],
                     body['Loop Num'] & 0xffffffff, *settings[6:])
        elif kind == 'InitialFrame':
            self.tag_ref(len(self.out) + 4, body['Tags'])
            self.put(settings[0], 0, *settings[2:5], self.string(self.source.string(settings[5])),
                     settings[6], self.string(self.source.string(settings[7])), *settings[8:])
        elif kind == 'Event':
            self.put(event_index)
        else:
            self.put(*settings)

    def child(self, kind, entry):
        if isinstance(entry, int):
            self.put(entry)
        elif kind == 'BoolSelector':
            self.put(entry.get('Condition True', entry.get('Condition False')))
        else:
            if kind == 'PreviousTagSelector':
                self.tag_ref(len(self.out), entry['Tags'])
                self.put(0xffffffff)
            elif kind in ('FloatSelector', 'OneDimensionalBlender'):
                if 'Default' in entry:
                    self.put(0, self.string(entry['Default']), 0, 0)
                else:
                    self.put(0, bits(entry['Condition Min']), 0, bits(entry['Condition Max']))
            elif kind == 'RandomSelector':
                self.put(0, bits(entry['Weight']))
            else:
                value = entry.get('Default', entry.get('Condition'))
                self.put(0, self.string(value) if kind == 'StringSelector' else value)
            self.put(entry['Node Index'])

    def links(self, kind, body):
        children = body.get('Child Nodes', [])
        events = body.get('Events', [])
        frames = body.get('Frame Controls', [])
        start = 0
        for refs in ((), (), children, (), events, frames):
            count = len(refs)
            self.out.extend((count, start))
            start += count
        table = len(self.out)
        self.out.extend(bytes(start*4))
        for i, ref in enumerate(children + events + frames):
            self.patch(table + i*4, len(self.out))
            self.child(kind, ref)

    def event(self, event):
        triggers, holds, tracks = event
        self.put(triggers, holds)
        tables = []
        for name, flags, length, timing, args in tracks:
            tables.append((len(self.out) + 8, args))
            self.put(self.string(name), flags, 0, length, *timing)
        values = []
        for pointer, args in tables:
            self.patch(pointer, len(self.out))
            self.put(len(args))
            for arg in args:
                values.append((len(self.out), arg))
                self.put(0)
        for pointer, (kind, control, value) in values:
            self.patch(pointer, kind << 28 | len(self.out))
            self.put(control, self.string(value) if kind == 4 else value)

    def metadata(self, h):
        # One transition group with one float parameter. Relocate the
        # command names, parameter name and pointer to the transition.
        src = self.source
        old = src.header
        h[21] = len(self.out)
        transition = list(src.words(old[21], 13))
        transition[4] = h[21] + 20
        for i in (5, 6, 8):
            transition[i] = self.string(src.string(transition[i]))
        self.put(*transition)

        h[8] = len(self.out)
        self.put(*src.bb_layout)
        for entries in self.doc['Blackboard'].values():
            for entry in entries:
                self.put(self.string(entry['Name']))
        for kind, entries in self.doc['Blackboard'].items():
            for entry in entries:
                value = entry['Init Value']
                self.put(self.string(value) if kind == 'string' else bits(value) if kind == 'float' else value)

        h[13] = len(self.out)
        pos = old[13]
        for _ in range(h[6]):
            count, name, extra = src.words(pos, 3)
            self.put(count, self.string(src.string(name)), self.string(src.string(extra)))
            pos += 12
            for _ in range(count):
                bone, flags = src.words(pos, 2)
                self.put(self.string(src.string(bone)), flags)
                pos += 8

        groups = self.doc['Bone Groups']
        h[18], h[19] = len(self.out), len(groups)
        self.out.extend(bytes(16*len(groups)))
        for i, group in enumerate(groups):
            self.patch(h[18] + i*16, len(self.out), self.string(group['Name']),
                       len(group['Bones']), group['Unknown'])
            for bone in group['Bones']:
                self.put(self.string(bone['Name']), bits(bone['Unknown']))

        h[16] = h[22] = len(self.out)
        for tags in (self.doc['Valid Tags'], *self.tag_refs):
            for pointer in self.tag_refs.get(tags, ()):
                self.patch(pointer, len(self.out))
            self.put(len(tags), *(self.string(tag) for tag in tags))
        for key in (23, 26, 10):
            h[key] = len(self.out)
            self.put(0)

    def build(self):
        h = list(self.source.header)
        h[2] = self.string(self.doc['Metadata']['Filename'])
        for command in self.doc['Commands']:
            self.put(self.string(command['Name']), *command['Fields'], command['Node Index'])
        nodes = self.doc['Nodes']
        h[4] = len(nodes)
        h[5] = sum(n['Node Type'] == 'Event' for n in nodes)
        table = len(self.out)
        h[12] = table + NODE*len(nodes)
        self.out.extend(bytes(NODE*len(nodes) + 4*h[5]))
        syncs, events = [], []
        for i, node in enumerate(nodes):
            if node['Node Index'] != i:
                raise ValueError('ASB node numbering changed')
            self.tag_ref(table + NODE*i + 4, node.get('Tags'))
        for i, node in enumerate(nodes):
            kind, body = node['Node Type'], node['Body']
            pos = table + NODE*i
            flags = LAYOUT[kind][0] | node['Flags'] << 24
            if 'Sync Controls' in node:
                flags |= 1 << 16
            self.patch(pos, flags, 0, len(self.out), 0, len(syncs))
            self.out[pos+20:pos+36] = UUID(node['GUID']).bytes_le
            if 'Sync Controls' in node:
                syncs.append(node['Sync Controls'])
            self.prefix(kind, body, len(events))
            self.links(kind, body)
            if kind == 'Event':
                events.append(body['Event'])

        h[15], h[7] = len(self.out), len(syncs)
        self.put(*range(len(syncs)))
        h[14] = len(self.out)
        for i, (mode, guid, _) in enumerate(syncs):
            self.put(mode, h[14] + 24*len(syncs) + 12*i, *guid)
        for _, _, settings in syncs:
            self.put(*settings)
        h[11] = len(self.out)
        self.put(0)
        for i, event in enumerate(events):
            self.patch(h[12] + 4*i, len(self.out))
            self.event(event)
        self.metadata(h)
        h[9], h[20] = len(self.out), len(self.pool)
        self.patch(0, *h)
        return bytes(self.out + self.pool)
