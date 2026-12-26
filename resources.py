"""Build-time metadata only. No access to the user's garage.
name64 from Kerosene tools/re/wardrobe_audit/scripts/npc_kits.py, MIT.
"""
from pathlib import Path
import json
import re

M64 = (1 << 64) - 1


def _rotl(x, r):
    return ((x << r) | (x >> (64 - r))) & M64


def _fmix(k):
    k ^= k >> 33
    k = (k * 0xff51afd7ed558ccd) & M64
    k ^= k >> 33
    k = (k * 0xc4ceb9fe1a85ec53) & M64
    return k ^ (k >> 33)


def name64(s):
    """MurmurHash3 x64 128 (seed 0) of the lower-case name, low 64 bits: banshee -> 4892be1f9e76de37."""
    data = s.lower().encode()
    n = len(data)
    h1 = h2 = 0
    c1, c2 = 0x87c37b91114253d5, 0x4cf5ad432745937f
    for i in range(n // 16):
        k1 = int.from_bytes(data[i * 16:i * 16 + 8], 'little')
        k2 = int.from_bytes(data[i * 16 + 8:i * 16 + 16], 'little')
        k1 = (_rotl((k1 * c1) & M64, 31) * c2) & M64
        h1 ^= k1
        h1 = (((_rotl(h1, 27) + h2) & M64) * 5 + 0x52dce729) & M64
        k2 = (_rotl((k2 * c2) & M64, 33) * c1) & M64
        h2 ^= k2
        h2 = (((_rotl(h2, 31) + h1) & M64) * 5 + 0x38495ab5) & M64
    t = data[n // 16 * 16:]
    if len(t) > 8:
        h2 ^= (_rotl((int.from_bytes(t[8:], 'little') * c2) & M64, 33) * c1) & M64
    if t:
        h1 ^= (_rotl((int.from_bytes(t[:8], 'little') * c1) & M64, 31) * c2) & M64
    h1 ^= n
    h2 ^= n
    h1 = (h1 + h2) & M64
    h2 = (h2 + h1) & M64
    h1, h2 = _fmix(h1), _fmix(h2)
    return (h1 + h2) & M64


here = Path(__file__).resolve().parent
data = here / 'vendor' / 'Kerosene' / 'data'
titles, keys = {}, {}
for line in (data/'vehicles.txt').read_text('utf8').splitlines():
    if line.startswith('#') or '|' not in line:
        continue
    _, model, key, extra, *_ = (line+'|||').split('|')
    keys.setdefault(model, int(key,16) if key else name64(model))
    if extra.startswith('title='):
        titles[model] = extra[6:].split(';')[0]
assert keys['cometretro'] == 0xD13C87879EDBAE35
kits, excluded = [], []
for line in (data/'vehicle_parts.txt').read_text('utf8').splitlines():
    if line.startswith('K|'):
        _, model, kit, label, presets = line.split('|')
        ids = [p for p in presets.split(',') if p and p not in ('526BC3A0','6459677B','691E2C3B')]
        kits.append(f'    {{0x{keys[model]:016X}ull, "{model}", {json.dumps(titles.get(model,model))}, 0x{kit}u, 0x{ids[0] if ids else "0"}u}},')
    if re.fullmatch(r'P\|[0-9A-F]+\|(Dirt|Damage Scale) [0-9]+',line):
        excluded.append('0x'+line.split('|')[1]+'u')
excluded.sort()
assert '0x58B554BCu' in excluded
seed = (here/'resources'/'SeedVehicle.rrcar').read_text('utf8')
assert json.loads(seed)['partCount'] == 174
out = here/'build'
(out/'Models.inc').write_text('\n'.join(kits)+'\n', encoding='utf8')
(out/'Excluded.inc').write_text(', '.join(excluded)+'\n', encoding='utf8')
(out/'Seed.inc').write_text('R"rrcar('+seed+')rrcar"\n', encoding='utf8')
