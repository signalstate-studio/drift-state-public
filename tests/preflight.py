#!/usr/bin/env python3
import json
from pathlib import Path
import sys
root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'tools'))
import build
assert build.config()['audit_only']
assert not build.mmio_check()
# Deliberately create dummy stale artifacts; a successful simulator build must remove them.
build.SITE.mkdir(parents=True,exist_ok=True)
for p in (build.SITE/'firmware.fwsc',build.OUT/'preflight-test.fwsc'):
    assert not p.exists()
    p.write_bytes(b'NOT A FIRMWARE PACKAGE')
assert build.build()
r=json.loads((build.SITE/'build.json').read_text())
assert r['ok'] and r['wasm'] and not r['fwsc'] and r['audit_only']
assert not list(build.OUT.glob('*.fwsc')) and not (build.SITE/'firmware.fwsc').exists()
print('PASS source MMIO, simulator-only build, stale package cleanup')
