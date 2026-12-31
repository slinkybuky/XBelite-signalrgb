#!/usr/bin/env bash
set -euo pipefail

headers=$1
driver=$2
if ! grep -Eq '^CONFIG_HID=[ym]$' "$headers/.config" ||
   ! grep -qx 'CONFIG_HIDRAW=y' "$headers/.config" ||
   { [[ "$driver" == xpad ]] && ! grep -qx 'CONFIG_JOYSTICK_XPAD=m' "$headers/.config"; }; then
    echo "Compatible kernel headers, modular xpad (for xpad mode), and HIDRAW are required." >&2
    echo "Report an incompatible kernel at https://github.com/slinkybuky/XBelite-signalrgb/issues/new" >&2
    exit 1
fi

flags=()
if grep -qx 'CONFIG_CC_IS_CLANG=y' "$headers/.config"; then flags+=(LLVM=1); fi
make -C "$headers" M="$PWD" "${flags[@]}"
