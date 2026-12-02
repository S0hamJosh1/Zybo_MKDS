#!/usr/bin/env bash
# Overlay a freshly built rootfs with SDK-built game binaries and private assets.
set -euo pipefail
if [ "$#" -ne 4 ]; then
    echo "Usage: sudo bash $0 ROOTFS.tar.gz BINARY_DIRECTORY USA_ROM NEW_STAGING_DIRECTORY" >&2
    exit 2
fi
[ "$(id -u)" -eq 0 ] || { echo 'Root is required to preserve rootfs ownership.' >&2; exit 1; }
repo=$(cd "$(dirname "$0")/.." && pwd)
archive=$(realpath "$1")
binaries=$(realpath "$2")
rom=$(realpath "$3")
stage=$(realpath -m "$4")
case "$stage" in /|/dev|/dev/*|/proc|/proc/*|/sys|/sys/*) echo 'Unsafe staging directory.' >&2; exit 1;; esac
[ ! -e "$stage" ] && [ ! -L "$stage" ] || { echo "Refusing to overwrite $stage" >&2; exit 1; }
python3 "$repo/scripts/check_rom.py" "$rom" --region usa
for name in mkds-zybo zybo_diagnostics zybo_rix_smoke; do
    [ -s "$binaries/$name" ] || { echo "Missing $name" >&2; exit 1; }
done
# Require production FPGA builds, never the model or scripted test frontend.
for option in ZYBO_HEADLESS:BOOL=OFF ZYBO_GAME_TESTS:BOOL=OFF ZYBO_ENABLE_RASTERIX:BOOL=ON ZYBO_RASTERIX_MODEL:BOOL=OFF MKDS_REGION:STRING=usa; do
    grep -qx "$option" "$binaries/build-options.txt" || { echo "Missing build option $option" >&2; exit 1; }
done
grep -q '^ZYBO_SDK_TRIPLE:STRING=.' "$binaries/build-options.txt" || {
    echo 'Build with the matching PetaLinux SDK toolchain before staging.' >&2
    exit 1
}
(cd "$binaries" && sha256sum -c SHA256SUMS)
fingerprint=$(python3 "$repo/scripts/source_fingerprint.py")
[ "$fingerprint" = "$(cat "$binaries/source.sha256")" ] || { echo 'Binaries are stale; rebuild first.' >&2; exit 1; }
mkdir -p "$stage"
tar --numeric-owner -xpf "$archive" -C "$stage"
# Yocto normally links /var/log to volatile/log. Keep boot diagnostics on SD.
if [ -L "$stage/var/log" ]; then rm -- "$stage/var/log"; fi
install -d "$stage/opt/zybo-mkds" "$stage/etc/default" "$stage/mnt/sd" \
    "$stage/var/lib/zybo-mkds" "$stage/var/log/journal" \
    "$stage/etc/systemd/system/multi-user.target.wants" \
    "$stage/etc/systemd/journald.conf.d"
cat > "$stage/etc/systemd/journald.conf.d/zybo.conf" <<'JOURNAL'
[Journal]
Storage=persistent
SystemMaxUse=64M
RuntimeMaxUse=16M
JOURNAL
for name in mkds-zybo zybo_diagnostics zybo_rix_smoke; do
    install -m 0755 "$binaries/$name" "$stage/opt/zybo-mkds/$name"
done
install -m 0755 "$repo/linux/runtime/start-mkds" "$stage/opt/zybo-mkds/start-mkds"
install -m 0644 "$repo/linux/runtime/zybo-mkds.conf" "$stage/etc/default/zybo-mkds"
install -m 0644 "$repo/linux/runtime/zybo-mkds.service" "$stage/etc/systemd/system/zybo-mkds.service"
install -m 0644 "$rom" "$stage/mnt/sd/mario-us.nds"
chmod 0700 "$stage/var/lib/zybo-mkds"
ln -s ../zybo-mkds.service "$stage/etc/systemd/system/multi-user.target.wants/zybo-mkds.service"
# Keep serial login, but prevent a local text login from drawing over the game.
ln -sfn /dev/null "$stage/etc/systemd/system/getty@tty1.service"
install -m 0644 "$binaries/build-options.txt" "$stage/opt/zybo-mkds/build-options.txt"
install -m 0644 "$binaries/SHA256SUMS" "$stage/opt/zybo-mkds/SHA256SUMS"
install -m 0644 "$binaries/source.sha256" "$stage/opt/zybo-mkds/source.sha256"
echo "Staged persistent rootfs and automatic FPGA-test/game startup at $stage"
