#!/bin/sh
# Keep the screen awake
xset s off -dpms

# Hide the mouse pointer
unclutter -idle 0.1 &

# Boot straight into the PS2 BIOS fullscreen with zero menus
exec pcsx2 --fullscreen --nogui
