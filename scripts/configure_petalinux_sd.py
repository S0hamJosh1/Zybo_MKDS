#!/usr/bin/env python3
"""Configure an XSA-imported PetaLinux 2024.2 project for the Zybo SD image.

Run install_petalinux.py first. PetaLinux regenerates its derived configuration
on the next petalinux-build or petalinux-config --silentconfig invocation.
"""
import argparse
from pathlib import Path
import re


def configure(path, values):
    text = path.read_text()
    for key, value in values.items():
        pattern = rf'^(?:{re.escape(key)}=.*|# {re.escape(key)} is not set)$'
        line = f'# {key} is not set' if value is None else f'{key}={value}'
        if re.search(pattern, text, re.M):
            text = re.sub(pattern, lambda _: line, text, flags=re.M)
        else:
            text = text.rstrip() + '\n' + line + '\n'
    path.write_text(text, newline='\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('project', type=Path)
    parser.add_argument('--jobs', type=int, default=4)
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error('--jobs must be positive')
    project = args.project.resolve()
    config = project/'project-spec/configs/config'
    rootfs = project/'project-spec/configs/rootfs_config'
    conf = project/'project-spec/meta-user/conf/petalinuxbsp.conf'
    for path in (config, rootfs, conf):
        if not path.is_file():
            parser.error(f'Missing imported PetaLinux project file: {path}')
    configure(config, {
        'CONFIG_SUBSYSTEM_ROOTFS_INITRD': None,
        'CONFIG_SUBSYSTEM_ROOTFS_INITRAMFS': None,
        'CONFIG_SUBSYSTEM_ROOTFS_EXT4': 'y',
        'CONFIG_SUBSYSTEM_SDROOT_DEV': '"/dev/mmcblk0p2"',
        'CONFIG_SUBSYSTEM_EXTRA_BOOTARGS': '"uio_pdrv_genirq.of_id=generic-uio"',
        'CONFIG_SUBSYSTEM_RFS_FORMATS': '"ext4 tar.gz"',
        'CONFIG_YOCTO_BB_NUMBER_THREADS': f'"{args.jobs}"',
        'CONFIG_YOCTO_BB_NUMBER_PARSE_THREADS': f'"{args.jobs}"',
        'CONFIG_YOCTO_PARALLEL_MAKE': f'"{args.jobs}"',
    })
    configure(rootfs, {
        'CONFIG_Init-manager-sysvinit': None,
        'CONFIG_Init-manager-systemd': 'y',
        'CONFIG_libstdcPLUSPLUS': 'y',
        'CONFIG_usbutils': 'y',
        'CONFIG_zybo-rix-dma': 'y',
        'CONFIG_alsa-utils-aplay': 'y',
    })
    extra = ('\n# Zybo native game runtime and matching C++ SDK.\n'
             'IMAGE_INSTALL:append = " libstdc++ libgcc usbutils"\n'
             'SDKIMAGE_FEATURES:append = " dev-pkgs"\n')
    text = conf.read_text()
    if extra not in text:
        conf.write_text(text + extra, newline='\n')
    print('Configured SD/ext4, systemd, USB keyboard and game runtime packages.')


if __name__ == '__main__':
    main()
