#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 1 ]]; then
    echo "Usage: $0 OUTPUT" >&2
    exit 1
fi

repo=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
output=$1
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
mkdir "$work/sources"

# These revisions match the two exact patch bases and are included in the installer.
xpad_rev=5dc4958ddcfbc9aab02dc9852bd36cda4d149514
xbelite2_rev=8aa3f514b5e7ae93f83af3f4b1e5b5a916922bb9
kernel_url="https://raw.githubusercontent.com/torvalds/linux/$xpad_rev"
xbelite2_url="https://raw.githubusercontent.com/lemonxah/xbelite2/$xbelite2_rev"
curl -fsSL "$kernel_url/drivers/input/joystick/xpad.c" -o "$work/sources/xpad.c"
curl -fsSL "$xbelite2_url/kmod/xbelite2.c" -o "$work/sources/xbelite2.c"
curl -fsSL "$kernel_url/LICENSES/preferred/GPL-2.0" -o "$work/sources/GPL-2.0"
printf '%s  %s\n' \
    8e5e3ff0ead50a12c67d1357354d1176727a93c29185d2047d8f7ab7270b6b2d "$work/sources/xpad.c" \
    e1a02d6e573209395d665711ead0ed60309a2a4733eca69b02f42fc2e68beea1 "$work/sources/xbelite2.c" |
    sha256sum --check --status
printf '%s\n' "$kernel_url/drivers/input/joystick/xpad.c" "$xbelite2_url/kmod/xbelite2.c" > "$work/sources/UPSTREAM"

tar -C "$repo" -czf "$work/payload.tar.gz" \
    install-linux.sh uninstall-linux.sh 'XBOX Elite Wireless Controller Series 2.js' \
    linux/dkms-build.sh linux/driver-guard.sh linux/manage-driver.sh \
    linux/xbelite-signalrgb-fallback.desktop linux/xbelite-signalrgb-guard.service \
    linux/patches -C "$work" sources
xxd -i -n installer_payload "$work/payload.tar.gz" > "$work/installer-payload.h"
read -r -a gtk_cflags <<< "$(pkg-config --cflags gtk+-3.0 gio-unix-2.0)"
read -r -a gtk_libs <<< "$(pkg-config --libs gtk+-3.0 gio-unix-2.0)"
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -I "$work" "${gtk_cflags[@]}" \
    "$repo/linux/installer.c" "$repo/linux/restart-signalrgb.c" "${gtk_libs[@]}" -o "$work/installer"
install -m755 "$work/installer" "$output"
