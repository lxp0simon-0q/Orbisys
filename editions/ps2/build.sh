#!/bin/sh
# Build the Orbisys root filesystem and the native menu binary.
#
# Runs natively on Alpine, or re-executes itself inside alpine:3.20 with Docker
# when you are on another distro (that is how CI runs it too).
#
#   ./editions/ps2/build.sh
#
# Outputs:
#   build/ps2-rootfs/          staged root filesystem (bootable as an initramfs)
#   build/ps2/vmlinuz          Alpine linux-lts kernel taken from that rootfs
#   build/ps2/initramfs.gz     the rootfs as a compressed cpio archive

set -eu

EDITION=${EDITION:-ps2}
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)

# --- bootstrap: no apk here means we are not on Alpine yet ------------------
if ! command -v apk >/dev/null 2>&1; then
    if ! command -v docker >/dev/null 2>&1; then
        echo "error: this script needs Docker, or an Alpine host with apk" >&2
        exit 1
    fi
    # The container runs as root, so it is told who should own the output and
    # hands build/ back at the end; otherwise make-iso.sh cannot write there.
    exec docker run --rm \
        -v "$REPO:/src" -w /src \
        -e EDITION="$EDITION" \
        -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" \
        alpine:3.20 sh "editions/$EDITION/build.sh"
fi

cd "$REPO"

ROOTFS=${ROOTFS:-$REPO/build/$EDITION-rootfs}
OUTDIR=${OUTDIR:-$REPO/build/$EDITION}
ALPINE_BRANCH=${ALPINE_BRANCH:-v3.20}
ARCH=x86_64
MIRROR=${MIRROR:-https://dl-cdn.alpinelinux.org/alpine}

PKG_LIST="editions/$EDITION/packages.list"
[ -f "$PKG_LIST" ] || { echo "error: no $PKG_LIST" >&2; exit 1; }

echo "==> toolchain (build-only, not installed into the image)"
# linux-headers is required: the menu includes <linux/fb.h>, <linux/input.h>,
# <linux/kd.h> and <linux/vt.h>, which gcc/musl-dev do not ship.
apk add --no-cache --virtual .orbisys-build gcc musl-dev linux-headers >/dev/null

echo "==> compiling orbisys-menu"
mkdir -p build "$OUTDIR"
cc -std=c99 -O2 -Wall -Wextra -static \
   -o build/orbisys-menu src/orbisys-menu.c -lm
build/orbisys-menu --selftest

echo "==> alpine rootfs ($ALPINE_BRANCH/$ARCH)"
rm -rf "$ROOTFS"
mkdir -p "$ROOTFS/etc/apk/keys" "$ROOTFS/boot" "$ROOTFS/usr/bin" \
         "$ROOTFS/media" "$ROOTFS/mnt" "$ROOTFS/tmp"
cp /etc/apk/keys/*.rsa.pub "$ROOTFS/etc/apk/keys/"

# shellcheck disable=SC2046
apk add --root "$ROOTFS" --initdb --arch "$ARCH" \
    --repository "$MIRROR/$ALPINE_BRANCH/main" \
    --repository "$MIRROR/$ALPINE_BRANCH/community" \
    $(grep -v '^[[:space:]]*#' "$PKG_LIST" | grep -v '^[[:space:]]*$' | tr '\n' ' ')

chmod 1777 "$ROOTFS/tmp"

echo "==> overlaying Orbisys"
cp -R shared-base/. "$ROOTFS"/
if [ -d "editions/$EDITION/rootfs" ]; then
    cp -R "editions/$EDITION/rootfs/." "$ROOTFS"/
fi
mkdir -p "$ROOTFS/usr/bin"
cp -f build/orbisys-menu "$ROOTFS/usr/bin/orbisys-menu"
chmod 0755 "$ROOTFS/usr/bin/orbisys-menu" "$ROOTFS/init" "$ROOTFS/opt/bootlocal.sh"

echo "==> module dependency map"
# Inside the container uname reports the build host's kernel, so depmod must be
# told which kernel the modules belong to or it maps the wrong (empty) tree.
KVER=$(ls "$ROOTFS/lib/modules" 2>/dev/null | head -n 1)
[ -n "$KVER" ] || { echo "error: $ROOTFS/lib/modules is empty; is linux-lts in $PKG_LIST?" >&2; exit 1; }
chroot "$ROOTFS" /sbin/depmod -a "$KVER" || {
    echo "error: depmod failed for kernel $KVER; modules would not load" >&2
    exit 1
}

KERNEL="$ROOTFS/boot/vmlinuz-lts"
[ -f "$KERNEL" ] || { echo "error: $KERNEL missing; is linux-lts in packages.list?" >&2; exit 1; }
cp -f "$KERNEL" "$OUTDIR/vmlinuz"

echo "==> trimming"
# Only things nothing on the running system can need: the build-time
# initramfs, manual pages, package docs, the apk download cache, and the kernel
# image now that it has been copied out to $OUTDIR.
#
# /lib/firmware and /lib/modules are deliberately left alone. Firmware is what
# makes the Wi-Fi, GPU, audio and Ethernet chips on real machines work, and
# drivers are what bind them; deleting either only saves space on the machines
# that then cannot boot properly.
for p in "$ROOTFS"/boot/initramfs-* "$ROOTFS"/boot/vmlinuz-* \
         "$ROOTFS"/boot/System.map-* "$ROOTFS"/boot/config-* \
         "$ROOTFS"/usr/share/man/* "$ROOTFS"/usr/share/doc/* \
         "$ROOTFS"/usr/share/info/* "$ROOTFS"/var/cache/apk/*; do
    if [ -e "$p" ]; then
        rm -rf "$p"
    fi
done

# Firmware must survive the trim; fail loudly rather than ship an ISO whose
# hardware support silently disappeared.
FW="$ROOTFS/lib/firmware"
if [ -d "$FW" ]; then
    MODS=$(ls "$FW" | wc -l)
    [ "$MODS" -gt 0 ] || { echo "error: $FW is empty after trimming" >&2; exit 1; }
    echo "    firmware kept: $MODS entries under /lib/firmware"
else
    echo "    warning: no $FW (packages.list installs none)" >&2
fi

echo "==> initramfs"
( cd "$ROOTFS" && find . -print | cpio -o -H newc ) > "$OUTDIR/initramfs.cpio"
gzip -9 -c "$OUTDIR/initramfs.cpio" > "$OUTDIR/initramfs.gz"
rm -f "$OUTDIR/initramfs.cpio"

echo "==> done"
du -h "$OUTDIR/vmlinuz" "$OUTDIR/initramfs.gz" | sed 's/^/    /'
[ -d "$ROOTFS/lib/firmware" ] && du -sh "$ROOTFS/lib/firmware" | sed 's/^/    kept: /'

# Running in the bootstrap container as root: give the checkout back to the
# user who started the build, or the next step cannot touch build/.
if [ -n "${HOST_UID:-}" ] && [ "$(id -u)" = 0 ]; then
    chown -R "$HOST_UID:${HOST_GID:-$HOST_UID}" build 2>/dev/null || true
fi

echo "    next: ./editions/$EDITION/make-iso.sh"
