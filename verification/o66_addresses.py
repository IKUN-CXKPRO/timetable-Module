"""Exact O66 native seam addresses for shared firmware regression probes.

Only converts addresses in test fixtures; never rewrites firmware or production
ELF instructions. Each target still compiles against its own production headers.
"""
import json
from pathlib import Path


def address_map(target):
    if target == 'o66-3.1.33':
        return lambda value: value
    path = Path(__file__).resolve().parents[1] / 'firmwares' / target / 'symbols' / 'probe-addresses.json'
    records = json.loads(path.read_text())
    assert records['target'] == target
    addresses = {int(k, 16): int(v, 16) for k, v in records['addresses'].items()}

    def address(value):
        # Explicit identity entries are required too: an omitted address must
        # not silently keep a different firmware's native hook location.
        return addresses[value]

    return address
