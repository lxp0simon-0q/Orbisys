# Orbisys

A lightweight Linux image that boots your PC straight into a classic console menu — no desktop, no taskbar, no window manager, and **no emulator**.

> **⚠️ Experimental release.** This is a preview (`v0.1.0-experimental`). It has not yet been booted on real hardware by the maintainer, the ISO is produced by CI on every push, and things may break. Expect rough edges, and do not put it on a machine you care about without a backup.

Most retro setups slap a full-screen launcher on top of Windows or a bloated Linux desktop. Orbisys strips all of that out: the machine powers on and lands in the console menu, drawn natively into the framebuffer.

![Orbisys-PS2 main menu](docs/main.png)

| System Configuration | Browser |
|---|---|
| ![System Configuration](docs/sysconf.png) | ![Browser](docs/browser.png) |

---

### The Lineup

* **Orbisys-PS2** — the floating blue orbs, the ambient glow, and the Browser / System Configuration screen. Buildable today.
* **Orbisys-PS1** *(Planned)* — the orange diamond boot into the Memory Card and CD Player menu.
* **Orbisys-Xbox** *(Planned)* — green plasma boot and the wireframe dashboard.
* **Orbisys-360** *(Planned)* — the 2005 swoosh into the original NXE Blades.

---

### The BIOS Question

You cannot ship a console BIOS, and Orbisys does not need one.

- The PS2 firmware (`bios.bin` / OSDSYS) is Sony's copyrighted code. Redistributing it is not legal, and the only way to obtain it is to dump it from a console you own.
- Running real firmware requires either real hardware or an emulator. Orbisys deliberately has neither: an emulator inside the boot path means a heavy userspace, GPU stacks, and a BIOS file you are not allowed to hand out.
- So Orbisys **reimplements the interface**. `src/orbisys-menu.c` draws the whole thing itself — the drifting orbs, the highlight bar, the Browser and System Configuration screens, the clock — with circles and gradients, straight into `/dev/fb0`. No firmware, no ROMs, no Sony assets, nothing to license.

The result is what you actually asked for: the PC behaves like a console, natively, from the first frame of the kernel. The menu is one small static binary and needs no X server, no Mesa and no drivers beyond the kernel's own framebuffer console.

If you specifically want the *real* OSDSYS screen, that has to happen on a real PS2 — or in an emulator on a normal desktop. It is not part of this image.

---

### How It Boots

1. **Alpine kernel + initramfs.** `linux-lts` and a small `apk`-built root filesystem are packed into one compressed cpio archive, so the whole OS lives in RAM and boots in seconds. Budget 2 GB of RAM for this first release — the rootfs is not trimmed yet and the archive lands well over 500 MB. Shrinking it is the next thing on the list.
2. **`/init`** mounts `/proc`, `/sys`, `/dev`, runs `shared-base/opt/bootlocal.sh` (audio and controller modules, optional chime), then hands over to busybox `init`.
3. **`/etc/inittab`** starts `orbisys-menu` on `tty1`. That is the console: no getty, no shell prompt, no X.
4. **Framebuffer, not X.** The menu maps `/dev/fb0` with `mmap`, draws a 640×448 canvas (integer-scaled and letterboxed to your resolution), and reads the keyboard from `/dev/input/event*`. It sets `KD_GRAPHICS` on the VT so the kernel console stops painting over it.

---

### The Linux Escape Hatch

It looks like a console, but it is a normal Linux box underneath.

| From | Key | Result |
|---|---|---|
| The menu | `Alt + F2` | Root shell on `tty2` |
| Anywhere | `Ctrl + Alt + F2` | Root shell on `tty2` |
| The shell | `Ctrl + Alt + F1` | Back to the menu |
| Anywhere | `Ctrl + Alt + F3` | Root shell on `tty3` |

The shell is passwordless **on purpose** — this is an appliance image, and the escape hatch is the point. Do not expose it on a machine you do not control.

---

### Controls

| Key | Action |
|---|---|
| `Up` / `Down` | Move the selection |
| `Enter` | Open Browser, or activate a System Configuration row |
| `Esc` / `Backspace` | Back |
| `Alt + F2` | Linux shell |

`System Configuration` shows the version, kernel, machine and RAM, and has working **Restart** and **Shut down** rows.

---

### Build It

Three ways, same output: `Orbisys-PS2.iso`.

#### 1. GitHub Actions

Push to `main`, open a pull request, or run the workflow manually. The ISO lands in the run's artifacts, with a `.sha256` next to it.

#### 2. One command, needs Docker

```sh
./editions/ps2/build.sh      # rootfs + menu binary (runs inside alpine:3.20)
./editions/ps2/make-iso.sh   # needs xorriso + isolinux + syslinux-common
```

`build.sh` detects that your host is not Alpine and re-executes itself in an `alpine:3.20` container, so the musl-linked menu binary always matches the runtime.

#### 3. Plain Alpine commands (copy the files yourself)

Everything `build.sh` does, by hand, on any Alpine machine:

```sh
apk add gcc musl-dev linux-headers

# 1. the native menu
mkdir -p build
cc -std=c99 -O2 -static -o build/orbisys-menu src/orbisys-menu.c -lm
build/orbisys-menu --selftest

# 2. the root filesystem
mkdir -p build/ps2-rootfs/etc/apk/keys
cp /etc/apk/keys/*.rsa.pub build/ps2-rootfs/etc/apk/keys/
apk add --root build/ps2-rootfs --initdb --arch x86_64 \
  --repository https://dl-cdn.alpinelinux.org/alpine/v3.20/main \
  --repository https://dl-cdn.alpinelinux.org/alpine/v3.20/community \
  $(cat editions/ps2/packages.list)

# 3. overlay the Orbisys files
cp -R shared-base/. build/ps2-rootfs/
cp build/orbisys-menu build/ps2-rootfs/usr/bin/orbisys-menu
chmod 0755 build/ps2-rootfs/usr/bin/orbisys-menu \
           build/ps2-rootfs/init build/ps2-rootfs/opt/bootlocal.sh
chroot build/ps2-rootfs /sbin/depmod -a "$(ls build/ps2-rootfs/lib/modules | head -n1)"

# 4. kernel + initramfs
mkdir -p build/ps2
cp build/ps2-rootfs/boot/vmlinuz-lts build/ps2/vmlinuz
(cd build/ps2-rootfs && find . | cpio -o -H newc | gzip -9) > build/ps2/initramfs.gz

# 5. ISO
./editions/ps2/make-iso.sh
```

Write it to a USB stick with `dd if=Orbisys-PS2.iso of=/dev/sdX bs=4M status=progress`, or boot it in a VM. To see the menu without booting anything:

```sh
./build/orbisys-menu --render frame.ppm main   # also: browser, sysconf
```

The verbose entry in the boot menu (`loglevel=7 ORBISYS_VERBOSE=1`) is there because a silent boot with a black screen tells you nothing.

---

### Repo Layout

```text
Orbisys/
├── .github/workflows/     # CI: builds every edition in the matrix
├── src/orbisys-menu.c     # the native framebuffer menu (one static binary)
├── shared-base/           # files overlaid into every edition's rootfs
│   ├── init               # PID 1
│   ├── etc/inittab        # tty1 menu, tty2/tty3 root shells
│   └── opt/bootlocal.sh   # modules, mixer, optional chime
├── editions/
│   └── ps2/
│       ├── packages.list  # Alpine packages in the image
│       ├── build.sh       # rootfs + menu binary
│       └── make-iso.sh    # bootable ISO
├── tools/ppm2png.py       # preview debug renders as PNG
└── docs/                  # screenshots
```

Editions without their own `build.sh`/`make-iso.sh` inherit the PS2 ones; adding an edition means adding `editions/<name>/packages.list` to the workflow matrix, plus optionally a `rootfs/` overlay directory.

---

### Bring Your Own Assets

Nothing copyrighted ships in the image, and nothing needs to:

| Asset | Where | Why |
|---|---|---|
| Startup chime | `/usr/share/orbisys/startup.wav` | Plays at boot if present and `aplay` works |
| Console fonts | — | The menu carries its own 5×7 font |

---

### Legal

The code in this repository is your own to license. The *look* of a console menu is an homage, drawn from scratch — no Sony code, firmware, fonts or audio is included or required. Do not add a BIOS dump, ROM, or console audio to this repo or to a release artifact.

---

*Built solo on a 4GB RAM machine — contributions, driver tweaks, and testing feedback are always welcome.*

---

### Thanks

Thanks so much to my girlfriend for supporting this project.
