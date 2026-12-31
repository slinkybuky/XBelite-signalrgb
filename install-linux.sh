#!/usr/bin/env bash
set -euo pipefail

if (( EUID == 0 )); then
    echo "Run this installer as the desktop user." >&2
    exit 1
fi

elevate=sudo
if [[ ${XBELITE_GUI:-} == 1 ]]; then elevate=pkexec; fi

case ${1:-} in
    --xpad-source|--xbelite2-source)
        driver=${1#--}
        driver=${driver%-source}
        driver_source=${2:?Pass the driver source file.}
        shift 2
        ;;
    *)
        echo "Usage: $0 {--xpad-source|--xbelite2-source} DRIVER_SOURCE [PLUGINS_FOLDER]" >&2
        exit 1
        ;;
esac

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
plugin_dir="${1:-$(xdg-user-dir DOCUMENTS 2>/dev/null || echo "$HOME/Documents")/WhirlwindFX/Plugins}"
state_dir="$HOME/.local/share/xbelite-signalrgb"
legacy_unit="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user/xbelite-signalrgb.service"
plugin="XBOX Elite Wireless Controller Series 2.js"

mkdir -p -- "$plugin_dir"
plugin_dir=$(cd -- "$plugin_dir" && pwd)
if [[ ! -w "$plugin_dir" ]]; then
    echo "The SignalRGB plugins directory is not writable." >&2
    exit 1
fi

"$elevate" bash "$source_dir/linux/manage-driver.sh" install "$driver" "$driver_source" "$EUID"

# Clean up installations made by previous releases of the Linux bridge.
if [[ -f "$legacy_unit" ]]; then
    systemctl --user disable --now xbelite-signalrgb.service
    rm -- "$legacy_unit"
    systemctl --user daemon-reload
fi
rm -f -- "$state_dir/xbelite-bridge" "$state_dir/bridge.py"

install -Dm644 "$source_dir/$plugin" "$plugin_dir/$plugin"
install -d "$state_dir"
printf '%s\n' "$plugin_dir" > "$state_dir/plugin-directory"
printf 'Installed %s\nRestart SignalRGB to load the plugin.\n' "$plugin_dir/$plugin"
