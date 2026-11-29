#!/bin/sh
# Shared Orbisys boot tuning: audio and controller modules, optional chime.
# Silent by default. Set ORBISYS_VERBOSE=1 on the kernel command line to hear
# why something did not load instead of the boot failing quietly.

log() {
    [ "${ORBISYS_VERBOSE:-0}" = "1" ] && echo "orbisys: $*" >&2
    return 0
}

for m in snd-hda-intel usbhid xpad; do
    if modprobe "$m" 2>/dev/null; then
        log "loaded $m"
    else
        log "module $m not available on this kernel"
    fi
done

# Unmute master audio at boot, but only if ALSA tools and a mixer exist.
if command -v amixer >/dev/null 2>&1; then
    amixer -q sset Master 85% unmute 2>/dev/null || log "no Master mixer control"
fi

# Optional startup chime. Ship nothing copyrighted: drop your own file at
# /usr/share/orbisys/startup.wav and it plays on the next boot.
if [ -r /usr/share/orbisys/startup.wav ] && command -v aplay >/dev/null 2>&1; then
    aplay -q /usr/share/orbisys/startup.wav >/dev/null 2>&1 &
fi
