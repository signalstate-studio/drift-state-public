#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Explicit offline package generation; never communicates with USB."""
import hashlib
import json
import sys
import build

def main():
    out = build.OUT / 'hardware-test'
    out.mkdir(parents=True, exist_ok=True)
    target = out / 'DRIFT-STATE-RC50-test.fwsc'
    manifest = out / 'manifest.json'
    for p in (target, manifest):
        p.unlink(missing_ok=True)
    cfg = build.config()
    if cfg['platform'] != 'felucca' or cfg['version'] != '1.0.0-rc50' or cfg['product'] != 'FM-1_9222' or build.fm1pkg_make.KEY != 0x980F:
        raise build.BuildError('Unexpected firmware configuration; refusing package')
    errors = build.mmio_check()
    if errors:
        raise build.BuildError('\n'.join(errors))
    loader = build.build_loader()
    img, syms, dis, rt = build.build_app(cfg)
    errors, notes = build.check(img, syms, dis, rt)
    if errors:
        raise build.BuildError('\n'.join(errors))
    pkg = build.fm1pkg_make.ufw(build.fm1pkg_make.flash_image(img, build.fm1pkg_make.KEY), loader, cfg['product'])
    report = {'native':'PASS','physical':'NOT TESTED','firmware_version':cfg['version'],'kit':'RC50','product':cfg['product'],'sha256':hashlib.sha256(pkg).hexdigest(),'bytes':len(pkg),'notes':notes,'file':str(target.relative_to(build.ROOT))}
    target.write_bytes(pkg)
    manifest.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return 0

if __name__ == '__main__':
    try:
        sys.exit(main())
    except (build.BuildError, OSError) as exc:
        print('PACKAGE REFUSED: '+str(exc), file=sys.stderr)
        sys.exit(1)
