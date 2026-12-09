#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Compile/link native firmware and validate it, but never package or flash it."""
import json
import re
import sys
import build

def main():
    cfg = build.config()
    report = {"version": cfg['version'], "platform": cfg['platform'], "native": "NOT RUN", "physical": "NOT TESTED", "package_created": False, "errors": [], "notes": []}
    errors = build.mmio_check()
    report['source_mmio'] = 'FAIL' if errors else 'PASS'
    report['errors'] += errors
    try:
        if errors:
            raise build.BuildError('Source MMIO check failed')
        if cfg['platform'] != 'felucca':
            raise build.BuildError('Audit is restricted to the Felucca target')
        if not (build.TC / 'pi32v2/bin/clang').is_file():
            raise build.BuildError('JieLi PI32v2 compiler unavailable; run ./fm1 audit in Docker')
        loader = build.build_loader()
        image, syms, dis, rt = build.build_app(cfg)
        errors, notes = build.check(image, syms, dis, rt)
        def sym(name):
            m = re.search(r'^([0-9a-f]+) .*\s' + name + r'$', syms, re.M)
            if not m:
                raise build.BuildError('Missing linker symbol: ' + name)
            return int(m.group(1),16)
        report['memory_bytes'] = {'image':len(image),'image_limit':build.APP_SLOT,'ram':sym('_bss_end')-0x01C08000,'ram_limit':96*1024,'pool':sym('_pool_end')-0x01C20000,'pool_limit':0x54000,'loader_wrapped':len(loader)}
        report['errors'] += errors
        report['notes'] += notes
        report['native'] = 'FAIL' if errors else 'PASS'
    except (build.BuildError,OSError) as exc:
        report['errors'].append(str(exc))
        if (build.TC / 'pi32v2/bin/clang').is_file():
            report['native']='FAIL'
    build.OUT.mkdir(exist_ok=True)
    (build.OUT / 'hardware-audit.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return 0 if report['native']=='PASS' else 1

if __name__=='__main__':
    sys.exit(main())
