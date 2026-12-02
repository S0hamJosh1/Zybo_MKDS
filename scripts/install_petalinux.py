#!/usr/bin/env python3
"""Add project-owned files to an existing PetaLinux project; preserve user files."""
import argparse
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

def install(project):
    project = project.resolve()
    meta = project / 'project-spec/meta-user'
    if not (project / 'project-spec/configs/config').is_file() or not meta.is_dir():
        raise ValueError('Expected an existing PetaLinux project created from the exported XSA')
    plan = {}
    def owned(path, text):
        target = (meta / path).resolve()
        if not target.is_relative_to(project): raise ValueError('Destination escapes project')
        if target.exists() and target.read_text() != text:
            raise ValueError(f'Existing project file differs; merge it explicitly: {target}')
        plan[target] = text
    def append(path, text):
        target = (meta / path).resolve()
        if not target.is_relative_to(project): raise ValueError('Destination escapes project')
        old = plan.get(target, target.read_text() if target.exists() else '')
        plan[target] = old if text in old else old.rstrip() + '\n' + text + '\n'
    for source in (ROOT/'linux/recipes-modules/zybo-rix-dma').rglob('*'):
        if source.is_file(): owned(source.relative_to(ROOT/'linux'), source.read_text())
    owned(Path('recipes-kernel/linux/linux-xlnx/zybo-project.cfg'), (ROOT/'linux/zybo-kernel.cfg').read_text())
    append(Path('recipes-kernel/linux/linux-xlnx_%.bbappend'),
           'FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"\nSRC_URI += "file://zybo-project.cfg"')
    tree = (ROOT/'linux/system-user.dtsi').read_text().replace('/include/ "system-conf.dtsi"\n', '')
    owned(Path('recipes-bsp/device-tree/files/zybo-project.dtsi'), tree)
    owned(Path('recipes-bsp/device-tree/files/zybo-z7-board.dtsi'),
          (ROOT/'linux/zybo-z7-board.dtsi').read_text())
    main = meta/'recipes-bsp/device-tree/files/system-user.dtsi'
    if not main.is_file():
        raise ValueError('PetaLinux system-user.dtsi is missing; generate the project first')
    append(Path('recipes-bsp/device-tree/files/system-user.dtsi'), '/include/ "zybo-project.dtsi"')
    append(Path('recipes-bsp/device-tree/files/system-user.dtsi'), '/include/ "zybo-z7-board.dtsi"')
    append(Path('recipes-bsp/device-tree/device-tree.bbappend'),
           'FILESEXTRAPATHS:prepend := "${THISDIR}/files:"\nSRC_URI += "file://zybo-project.dtsi"')
    append(Path('recipes-bsp/device-tree/device-tree.bbappend'), 'SRC_URI += "file://zybo-z7-board.dtsi"')
    append(Path('conf/user-rootfsconfig'), 'CONFIG_zybo-rix-dma\nCONFIG_alsa-utils-aplay')
    # Validate the complete plan before changing anything. Re-running is idempotent.
    for path, text in plan.items():
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, newline='\n')
    return len(plan)

if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('project', type=Path)
    args = p.parse_args()
    print(f'Installed/checked {install(args.project)} files. See docs/DEPLOYMENT.md for rootfs/boot settings.')
