#!/bin/sh
# Load audio and USB controller kernel modules silently
modprobe snd-hda-intel 2>/dev/null
modprobe usbhid 2>/dev/null
modprobe xpad 2>/dev/null

# Unmute master audio at boot
amixer sset Master 85% unmute 2>/dev/null
