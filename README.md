# Orbisys

A lightweight Linux setup that boots your PC straight into classic console BIOS menus (PS1, PS2, OG Xbox, Xbox 360) with zero desktop clutter.

Most retro setups just slap a full-screen launcher on top of Windows or a bloated Linux desktop. Orbisys strips out the window manager, taskbar, and background junk so the console's own BIOS menu *is* your operating system. Turn on your PC, hear the startup chime, and you're immediately in the menu.

---

### The Lineup

* **Orbisys-PS2** *(In Progress)* — Floating blue orbs, ambient hum, and the classic Browser / System Configuration screen.
* **Orbisys-PS1** *(Planned)* — The moody orange diamond boot straight into the Memory Card and CD Player menu.
* **Orbisys-Xbox** *(Planned)* — Green plasma boot animation and the glowing wireframe dashboard.
* **Orbisys-360** *(Planned)* — Classic 2005 swoosh into the original sliding NXE Blades.

---

### How It Works Under the Hood

* **Alpine RAM Base:** Built on an ultra-lightweight Alpine Linux netboot kernel (`vmlinuz-lts`), so the core OS loads straight into RAM and boots in a couple of seconds.
* **No Desktop Environment:** Boots directly into a minimal `Xorg` session running the console BIOS shell full-screen with hardware-accelerated Mesa/Vulkan drivers.
* **Hidden Linux Access:** Even though it looks and acts like a standalone console, you can still hit `Ctrl + Alt + F2` (or trigger a hidden shortcut) anytime to drop into a real Linux terminal.

---

### Repo Layout

```text
Orbisys/
├── .github/workflows/   # Cloud ISO builders (GitHub Actions)
├── shared-base/         # Shared alpine kernel, GPU, audio, and controller configs
└── editions/
    ├── ps2/             # PlayStation 2 BIOS build
    ├── ps1/             # PlayStation 1 BIOS build
    ├── xbox-og/         # Original Xbox build
    └── xbox-360/        # Xbox 360 Blades build
```

---

*Built solo on a 4GB RAM machine—contributions, driver tweaks, and testing feedback are always welcome.*
