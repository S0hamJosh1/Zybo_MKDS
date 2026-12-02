#!/usr/bin/env bash
# Assemble a new image file. Never accepts a physical disk as the output.
set -euo pipefail
if [ "$#" -ne 3 ]; then
    echo "Usage: sudo bash $0 BOOT_DIRECTORY ROOTFS_DIRECTORY OUTPUT.img" >&2
    exit 2
fi
[ "$(id -u)" -eq 0 ] || { echo 'Root is required for loop devices.' >&2; exit 1; }
boot=$(realpath "$1")
rootfs=$(realpath "$2")
output=$(realpath -m "$3")
case "$output" in /dev/*|/proc/*|/sys/*) echo 'Output must be a new regular image file.' >&2; exit 1;; esac
case "$output" in *.img) ;; *) echo 'Output must end in .img' >&2; exit 1;; esac
[ ! -e "$output" ] && [ ! -L "$output" ] || { echo "Refusing to replace $output" >&2; exit 1; }
for name in BOOT.BIN image.ub boot.scr; do
    [ -s "$boot/$name" ] || { echo "Missing boot file: $name" >&2; exit 1; }
done
[ -x "$rootfs/opt/zybo-mkds/mkds-zybo" ] || { echo 'Game missing from root filesystem.' >&2; exit 1; }
[ -e "$rootfs/sbin/init" ] || [ -L "$rootfs/sbin/init" ] || { echo 'Linux init missing.' >&2; exit 1; }
[ -s "$rootfs/mnt/sd/mario-us.nds" ] || { echo 'Game assets missing.' >&2; exit 1; }
rom_hash=$(sha1sum "$rootfs/mnt/sd/mario-us.nds")
case "$rom_hash" in 691e00d9a5dd80b04f80cc7559503e8b06848785\ *) ;; *) echo 'Wrong game dump.' >&2; exit 1;; esac
mkdir -p "$(dirname "$output")"
loop=
cleanup() { if [ -n "$loop" ]; then losetup -d "$loop"; fi; }
trap cleanup EXIT
# 4 GiB image: 512 MiB FAT boot partition and the remainder ext4.
# Fits the identified 32 GB card; unused card space is left unallocated.
truncate -s 4G "$output"
sfdisk "$output" <<'PARTITIONS'
label: dos
unit: sectors

start=2048, size=1048576, type=c, bootable
start=1050624, type=83
PARTITIONS
loop=$(losetup --find --show --partscan "$output")
udevadm settle
for n in $(seq 1 20); do
    [ -b "${loop}p1" ] && [ -b "${loop}p2" ] && break
    sleep 0.1
done
[ -b "${loop}p1" ] && [ -b "${loop}p2" ] || { echo 'Loop partitions unavailable.' >&2; exit 1; }
mkfs.vfat -F 32 -n ZYBOBOOT "${loop}p1"
for name in BOOT.BIN image.ub boot.scr; do
    mcopy -i "${loop}p1" "$boot/$name" "::$name"
done
mkfs.ext4 -F -L ZYBOROOT -E lazy_itable_init=0,lazy_journal_init=0 -d "$rootfs" "${loop}p2"
fsck.vfat -n "${loop}p1"
e2fsck -fn "${loop}p2"
sync
losetup -d "$loop"
loop=
sha256sum "$output" > "$output.sha256"
echo "Verified filesystems in $output. No physical card has been written."
