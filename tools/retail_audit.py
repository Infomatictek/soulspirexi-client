"""Offline Soulspire audit. Does not run the game or export any retail code."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import sys
from collections import defaultdict
from retail_contract import CONFIG, MODULE, check


def u32(data, offset):
    return struct.unpack_from('<I', data, offset)[0]


def identify(data):
    offset = u32(data, 60)
    if (data[:2] != b'MZ' or data[offset:offset + 6] != b'PE\0\0L\x01'
            or data[offset + 24:offset + 26] != b'\x0b\x01'):
        raise ValueError('Expected an x86 retail image')
    digest = hashlib.sha256(data).hexdigest().upper()
    build = dict(sha256=digest, size=len(data), stamp=hex(u32(data, offset + 8)),
                 image=hex(u32(data, offset + 80)))
    return build, next((p for p in CONFIG['profiles'] if all(p[k] == v for k, v in build.items())), None)


def text_section(data):
    """Read the POL1 LZSS code section into memory for offline pattern checks only."""
    pe = u32(data, 60)
    sections = pe + 24 + struct.unpack_from('<H', data, pe + 20)[0]
    entries = {data[i:i+8].rstrip(b'\0'): i for i in range(
        sections, sections + 40 * struct.unpack_from('<H', data, pe + 6)[0], 40)}
    text = entries[b'.text']
    length = u32(data, text + 8)
    start = u32(data, text + 12)
    if start != 4096 or not 0 < length <= 16 << 20:
        raise ValueError('Unrecognized text layout')
    pos = u32(data, entries[b'POL1'] + 20)
    out = bytearray(start)
    while len(out) <= start + length:
        bits = data[pos]
        pos += 1
        for bit in range(7, -1, -1):
            if bits & (1 << bit):
                out.append(data[pos])
                pos += 1
            else:
                pair = data[pos] * 256 + data[pos + 1]
                pos += 2
                back = pair & 4095
                if not back:
                    if len(out) != start + length:
                        raise ValueError('Truncated text')
                    return bytes(out)
                for _ in range(3 + (pair >> 12)):
                    out.append(out[-back])
    raise ValueError('Unexpected text length')


def static_checks(code, profile):
    issues = []
    resolved = {}

    def unique(name, pattern):
        regex = b''.join(b'.' if t == '??' else re.escape(bytes.fromhex(t)) for t in pattern.split())
        hits = [m.start() for m in re.finditer(b'(?=' + regex + b')', code, re.S) if m.start() >= 4096]
        if len(hits) != 1:
            issues.append(f'{name} ({len(hits)} matches)')
            return None
        return hits[0]

    for name, row in CONFIG['layout'].items():
        site = unique(name, row['pattern'])
        if site is None:
            continue
        resolved[name] = site
        if 'operand' in row:
            other = unique(name + ' witness', row['witness'])
            value = u32(code, site + row['operand'])
            rva = value - 0x10000000
            if (not other or other == site or u32(code, other + 8) != value or rva % 4
                    or not len(code) <= rva <= int(profile['image'], 16) - 4):
                issues.append('operand ' + name)
        if 'callee' in row and (site + 5 + u32(code, site + 1)) % (1 << 32) != resolved.get(row['callee']):
            issues.append('call ' + name)
    source = (MODULE / 'hooks.cpp').read_text(encoding='utf8')
    patterns = re.findall(r'kPat(\w+)\[\]\s*= "([^"]+)"', source)
    patterns += [(f'inline{i}', s) for i, s in enumerate(re.findall(r'scan::find\(ffxi, "([^"]+)"', source))]
    for key, pattern in patterns:
        regex = b''.join(b'.' if t == '??' else re.escape(bytes.fromhex(t)) for t in pattern.split())
        hits = [m.start() for m in re.finditer(regex, code, re.S)]
        if len(hits) != (2 if key in ('MagicRowName', 'MeshVfn28') else 1):
            issues.append(f'pattern {key} ({len(hits)} matches)')
        if key == 'MeshVfn28' and len({(u32(code, i+9), (u32(code, i+15)+i) % 2**32) for i in hits}) != 1:
            issues.append('mesh resolver disagreement')
    return issues


def session(lines, pid=None):
    """Scope to the latest matching startup, even across PID reuse or interleaved launches."""
    active, core, messages = None, None, []
    for line in lines:
        entry = re.match(r'^\S+ \S+ \[(\d+)\] (.*)', line)
        if not entry or (pid and int(entry[1]) != pid):
            continue
        number, msg = int(entry[1]), entry[2]
        start = re.match(r'VanaCore\.Core v(\S+) loaded into process ', msg)
        if start:
            active, core, messages = number, start[1], []
        if active == number:
            messages.append(msg)
    return active, core, messages


def report(data, lines, pid=None, registry=None):
    issues = []
    try:
        build, profile = identify(data)
    except (ValueError, struct.error):
        build, profile = {}, None
    if build:
        try:
            issues += static_checks(text_section(data), build)
        except (IndexError, KeyError, ValueError, struct.error):
            issues.append('unsupported code section')
    if not profile:
        issues.append('unknown build')
    offline = not issues
    active, core, messages = session(lines, pid)
    if not active or core != CONFIG['core']:
        issues.append('missing startup or unsupported Core')
    seen, totals, headers, registries, adapters = defaultdict(list), [], [], [], []
    for msg in messages:
        if match := re.match(r'Signatures: FFXiMain\.dll is .*header (\w+), image (\w+)\)', msg):
            headers.append(tuple('0x' + x.lower().lstrip('0') for x in match.groups()))
        if match := re.match(r'Soulspire hook \[(\w+)\] .*?: (OK|FAIL)\b', msg):
            seen[match[1]].append(match[2])
        if match := re.match(r'Soulspire: VanaCore-native hooks ready \((\d+)/(\d+) active, caps=0x([\da-fA-F]+)\)', msg):
            totals.append((int(match[1]), int(match[2]), int(match[3], 16)))
        if match := re.match(r'Soulspire: loaded 66 Soul identities .* \(hash=([a-f0-9]+)\)', msg):
            registries.append(match[1])
        if match := re.match(r'Soulspire: retail adapter (\w+) ', msg):
            adapters.append(match[1])
        if msg.startswith('CRASH:'):
            issues.append('client crash')
    if not profile or headers != [(build['stamp'], build['image'])]:
        issues.append('session build mismatch')
    if not profile or adapters != [profile['id']]:
        issues.append('adapter not confirmed')
    if not registry or registries != [registry]:
        issues.append('registry not verified')
    required = CONFIG['features']
    passed = sum(seen.get(k) == ['OK'] for k in required)
    if len(totals) != 1 or totals[0][:2] != (passed, len(required)):
        issues.append('inconsistent or incomplete startup')
    caps = totals[0][2] if len(totals) == 1 else 0
    missing = int(CONFIG['mask'], 16) & ~caps
    if missing:
        issues.append(f'missing capabilities {missing:#x}')
    issues.extend('unexpected ' + k for k in sorted(set(seen) - set(required)))
    features = {}
    for key, spec in required.items():
        records = seen[key]
        if len(records) != 1 or records[0] != 'OK':
            issues.append(('missing ' if not records else 'duplicate ' if len(records) > 1 else 'failed ') + key)
        state = ('INCOMPATIBLE' if not profile else 'UNAVAILABLE' if not records else
                 'DEGRADED' if records != ['OK'] or missing & (1 << spec['capability']) else
                 'AVAILABLE' if offline else 'UNVERIFIED')
        features[key] = dict(expected='VALIDATED', observed=state, registrations=records, group=spec['group'])
    return dict(build=build, profile=profile and profile['id'], version=CONFIG['version'], core=core,
                session=active, registry=registries, offline=offline, required=len(required), active=passed,
                missingCapabilities=hex(missing), features=features, issues=issues, startupPassed=not issues,
                gameplay='UNVERIFIED', releaseReady=False)


if __name__ == '__main__':
    check()
    parser = argparse.ArgumentParser()
    parser.add_argument('dll', type=Path)
    parser.add_argument('--log', type=Path)
    parser.add_argument('--pid', type=int)
    parser.add_argument('--registry')
    parser.add_argument('--out', required=True, type=Path)
    args = parser.parse_args()
    result = report(args.dll.read_bytes(), args.log.read_text(errors='replace').splitlines() if args.log else [],
                    args.pid, args.registry)
    args.out.write_text(json.dumps(result, indent=2) + '\n')
    print(f"{result['profile']} offline={result['offline']} hooks {result['active']}/{result['required']} "
          f"gameplay UNVERIFIED\n" + '\n'.join(result['issues']))
    sys.exit(0 if result['startupPassed'] else 1)
