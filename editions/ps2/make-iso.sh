#!/bin/sh
# Turn the rootfs produced by build.sh into a bootable hybrid ISO.
#
#   ./editions/ps2/build.sh && ./editions/ps2/make-iso.sh
#
# Needs xorriso and the syslinux/isolinux boot files (Debian/Ubuntu:
# xorriso isolinux syslinux-common; Alpine: apk add xorriso syslinux).

set -eu

EDITION=${EDITION:-ps2}
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
cd "$REPO"

NAME="Orbisys-$(echo "$EDITION" | tr 'a-z' 'A-Z')"
STAGE="$REPO/build/$EDITION"
ISO="$REPO/$NAME.iso"

[ -f "$STAGE/vmlinuz" ] || { echo "error: run editions/$EDITION/build.sh first" >&2; exit 1; }
[ -f "$STAGE/initramfs.gz" ] || { echo "error: $STAGE/initramfs.gz missing" >&2; exit 1; }

command -v xorriso >/dev/null 2>&1 || { echo "error: xorriso is not installed" >&2; exit 1; }

find_file() {
    for p in "$@"; do
        if [ -f "$p" ]; then
            echo "$p"
            return 0
        fi
    done
    return 1
}

# Every distro parks the syslinux pieces somewhere else (Debian/Ubuntu keep the
# .c32 modules in /usr/lib/ISOLINUX, Alpine in /usr/share/syslinux), so try the
# usual places first and then search the package trees.
find_asset() {
    name=$1
    shift
    path=$(find_file "$@") && { echo "$path"; return 0; }
    path=$(find /usr /lib -name "$name" -type f 2>/dev/null | head -n 1)
    [ -n "$path" ] && { echo "$path"; return 0; }
    return 1
}

ISOLINUX_BIN=$(find_asset isolinux.bin \
                         /usr/lib/ISOLINUX/isolinux.bin \
                         /usr/share/syslinux/isolinux.bin \
                         /usr/lib/syslinux/bios/isolinux.bin) || {
    echo "error: isolinux.bin not found (install the isolinux package)" >&2
    exit 1
}
LDLINUX=$(find_asset ldlinux.c32 \
                    /usr/lib/ISOLINUX/ldlinux.c32 \
                    /usr/lib/syslinux/modules/bios/ldlinux.c32 \
                    /usr/share/syslinux/ldlinux.c32 \
                    /usr/lib/syslinux/ldlinux.c32) || {
    echo "error: ldlinux.c32 not found (install syslinux-common / syslinux)" >&2
    ls /usr/lib/ISOLINUX /usr/share/syslinux /usr/lib/syslinux 2>/dev/null | head -20 >&2
    exit 1
}

echo "==> staging $NAME"
rm -rf build/iso
mkdir -p build/iso/boot/isolinux
cp -f "$STAGE/vmlinuz"       build/iso/boot/vmlinuz
cp -f "$STAGE/initramfs.gz"  build/iso/boot/initramfs.gz
cp -f "$ISOLINUX_BIN"        build/iso/boot/isolinux/isolinux.bin
cp -f "$LDLINUX"             build/iso/boot/isolinux/ldlinux.c32

cat > build/iso/boot/isolinux/isolinux.cfg <<'EOF'
DEFAULT orbisys
PROMPT 0
TIMEOUT 30

LABEL orbisys
  MENU LABEL Orbisys
  KERNEL /boot/vmlinuz
  INITRD /boot/initramfs.gz
  APPEND quiet loglevel=3 console=tty0

LABEL debug
  MENU LABEL Orbisys (verbose boot)
  KERNEL /boot/vmlinuz
  INITRD /boot/initramfs.gz
  APPEND loglevel=7 console=tty0 ORBISYS_VERBOSE=1
EOF

# Optional hybrid MBR so the same ISO also works from a USB stick.
ISOHDPFX=$(find_asset isohdpfx.bin \
                     "$(dirname "$ISOLINUX_BIN")/isohdpfx.bin" \
                     /usr/lib/ISOLINUX/isohdpfx.bin \
                     /usr/share/syslinux/isohdpfx.bin) || ISOHDPFX=""

echo "==> building $ISO"
rm -f "$ISO"
if [ -n "$ISOHDPFX" ]; then
    echo "    hybrid boot: $ISOHDPFX"
    xorriso -as mkisofs -isohybrid-mbr "$ISOHDPFX" \
        -o "$ISO" \
        -V "$NAME" \
        -b boot/isolinux/isolinux.bin \
        -c boot/isolinux/boot.cat \
        -no-emul-boot -boot-load-size 4 -boot-info-table \
        build/iso
else
    echo "    hybrid boot: skipped (isohdpfx.bin not found), optical boot only"
    xorriso -as mkisofs \
        -o "$ISO" \
        -V "$NAME" \
        -b boot/isolinux/isolinux.bin \
        -c boot/isolinux/boot.cat \
        -no-emul-boot -boot-load-size 4 -boot-info-table \
        build/iso
fi

sha256sum "$ISO" > "$ISO.sha256"
echo "==> done"
ls -lh "$ISO"
cat "$ISO.sha256"
