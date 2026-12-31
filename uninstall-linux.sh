#!/usr/bin/env bash
set -euo pipefail

if (( EUID == 0 )); then
    echo "Run this uninstaller as the desktop user." >&2
    exit 1
fi

elevate=sudo
if [[ ${XBELITE_GUI:-} == 1 ]]; then elevate=pkexec; fi

bridge_dir="$HOME/.local/share/xbelite-signalrgb"
unit="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user/xbelite-signalrgb.service"
plugin="XBOX Elite Wireless Controller Series 2"

if [[ -n ${1:-} ]]; then
    plugin_dir=$1
elif [[ -f "$bridge_dir/plugin-directory" ]]; then
    plugin_dir=$(cat -- "$bridge_dir/plugin-directory")
else
    plugin_dir="$(xdg-user-dir DOCUMENTS 2>/dev/null || echo "$HOME/Documents")/WhirlwindFX/Plugins"
fi

if [[ -z "$plugin_dir" ]]; then
    echo "The installed plugin folder is empty. Pass the actual folder as the first argument." >&2
    exit 1
fi

if [[ -f "$unit" ]]; then
    systemctl --user disable --now xbelite-signalrgb.service
    rm -- "$unit"
    systemctl --user daemon-reload
fi

if [[ -f /etc/xbelite-signalrgb/driver ]]; then
    source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
    "$elevate" bash "$source_dir/linux/manage-driver.sh" remove
fi

remove_driver_rule=false
for driver in xpad xbelite2; do
    manifest="$bridge_dir/$driver-kernels"
    [[ -f "$manifest" ]] || continue
    while IFS= read -r kernel; do
        [[ "$kernel" =~ ^[[:alnum:]_.+-]+$ && "$kernel" != . && "$kernel" != .. ]] || continue
        module="/lib/modules/$kernel/updates/xbelite-signalrgb/$driver.ko"
        config="/etc/depmod.d/xbelite-signalrgb-$driver-$kernel.conf"
        if [[ -f "$module" || -f "$config" ]]; then
            "$elevate" rm -f -- "$module" "$config"
            if [[ -d "/lib/modules/$kernel" ]]; then "$elevate" depmod "$kernel"; fi
        fi
    done < "$manifest"
    rm -- "$manifest"
    remove_driver_rule=true
done
if "$remove_driver_rule"; then
    "$elevate" rm -f -- /etc/udev/rules.d/99-xbelite-signalrgb-xpad.rules
    "$elevate" udevadm control --reload-rules
    echo "Reboot to return to the original controller module."
fi

rm -f -- "$plugin_dir/$plugin.js" "$plugin_dir/$plugin.mjs" \
    "$bridge_dir/xbelite-bridge" "$bridge_dir/bridge.py" "$bridge_dir/plugin-directory" \
    "$bridge_dir/xbelite-installer" \
    "${XDG_DATA_HOME:-$HOME/.local/share}/applications/xbelite-signalrgb-uninstall.desktop"
rmdir -- "$bridge_dir" 2>/dev/null || true
echo "Uninstallation complete. Restart SignalRGB to unload the plugin."
