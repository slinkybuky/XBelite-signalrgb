#!/usr/bin/env bash
set -euo pipefail

kernel=$(uname -r)
issue=https://github.com/slinkybuky/XBelite-signalrgb/issues/new
state=/var/lib/xbelite-signalrgb
failure="$state/failure-$kernel"

if [[ ${1:-} == notify ]]; then
    if [[ -r "$failure" ]] && command -v notify-send >/dev/null; then
        notify-send 'Xbox lighting is disabled' "$(cat -- "$failure")"
    fi
    exit 0
fi

[[ $EUID == 0 ]]
[[ -f /etc/xbelite-signalrgb/driver ]] || exit 0
mapfile -t config < /etc/xbelite-signalrgb/driver
driver=${config[0]}
owner=${config[1]}
case "$driver" in xpad|xbelite2) ;; *) exit 1 ;; esac
[[ "$owner" =~ ^[0-9]+$ ]]
patched="xbelite_signalrgb_$driver"
package="xbelite-signalrgb-$driver/1.0.0"
mkdir -p /run/lock "$state"
exec 9>/run/lock/xbelite-signalrgb-guard.lock
flock 9

if [[ -f "$failure" ]]; then
    [[ ${1:-} == activate ]] || exit 0
    rm -- "$failure"
fi

rollback() {
    local reason=$1 message
    if [[ -d "/sys/module/$patched" ]] && ! modprobe -r "$patched"; then
        reason+=" The loaded patch could not be unloaded. Reboot to restore the original driver."
    fi
    if ! modprobe "$driver"; then
        reason+=" The original driver could not be reloaded automatically."
    fi
    if dkms status "$package" -k "$kernel" | grep -q ': installed'; then
        if ! dkms uninstall "$package" -k "$kernel"; then
            reason+=" DKMS could not remove the patch. Run the project uninstaller."
        fi
    fi
    message="$reason Kernel: $kernel. Please create a GitHub issue at $issue and include the installer output or journalctl -u xbelite-signalrgb-guard.service."
    printf '%s\n' "$message" > "$failure"
    printf '%s\n' "$message" >&2
    if command -v notify-send >/dev/null && [[ -S "/run/user/$owner/bus" ]]; then
        local account
        account=$(getent passwd "$owner" | cut -d: -f1) || return 1
        runuser -u "$account" -- env XDG_RUNTIME_DIR="/run/user/$owner" \
            DBUS_SESSION_BUS_ADDRESS="unix:path=/run/user/$owner/bus" \
            notify-send 'Xbox lighting is disabled' "$message" || true
    fi
    exit 1
}

if ! modinfo -k "$kernel" "$patched" >/dev/null 2>&1; then
    rollback 'The lighting patch did not build or install for this kernel. Using the original driver.'
fi

if [[ ! -d "/sys/module/$patched" ]]; then
    if [[ -d "/sys/module/$driver" ]] && ! modprobe -r "$driver"; then
        rollback 'The original driver could not be switched, so lighting was disabled.'
    fi
    if ! modprobe "$patched"; then
        rollback 'The patched driver failed to load. Check kernel module signing and DKMS build logs.'
    fi
fi

shopt -s nullglob
for usb in /sys/bus/usb/devices/*; do
    [[ -f "$usb/idVendor" && -f "$usb/idProduct" ]] || continue
    [[ $(<"$usb/idVendor") == 045e && $(<"$usb/idProduct") == 0b00 ]] || continue
    found=false
    for attempt in {1..20}; do
        [[ -d "$usb" ]] || { found=true; break; }
        inputs=( "$usb:"*/input/input*/event* )
        lights=( "$usb:"*/0003:045E:0B00.*/hidraw/hidraw* )
        if (( ${#inputs[@]} && ${#lights[@]} )) &&
           [[ $(readlink -f "$usb:1.0/driver/module") == "/sys/module/$patched" ]]; then
            found=true
            break
        fi
        sleep 0.25
    done
    if ! "$found"; then
        rollback 'The patched driver did not expose both gamepad input and HID lighting. Using the original driver.'
    fi
done
