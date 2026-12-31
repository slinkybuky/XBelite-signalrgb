#!/usr/bin/env bash
set -euo pipefail

[[ $EUID == 0 ]]
base=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
conf=/etc/xbelite-signalrgb
libexec=/usr/local/libexec/xbelite-signalrgb-guard
unit=xbelite-signalrgb-guard.service
unit_path="/etc/systemd/system/$unit"
rules=/etc/udev/rules.d/99-xbelite-signalrgb-xpad.rules
autostart=/etc/xdg/autostart/xbelite-signalrgb-fallback.desktop
issue=https://github.com/slinkybuky/XBelite-signalrgb/issues/new
kernel=$(uname -r)

remove_patch() {
    local driver=$1 package="xbelite-signalrgb-$1/1.0.0"
    local sources="/usr/src/xbelite-signalrgb-$1-1.0.0"
    if systemctl is-enabled --quiet "$unit"; then systemctl disable --now "$unit"; fi
    if [[ -d "/sys/module/xbelite_signalrgb_$driver" ]]; then
        if modprobe -r "xbelite_signalrgb_$driver"; then
            modprobe "$driver"
        else
            echo "Reboot to return to the original $driver driver." >&2
        fi
    fi
    if [[ -L "/var/lib/dkms/xbelite-signalrgb-$driver/1.0.0/source" ]]; then
        dkms remove "$package" --all
    fi
    rm -f -- "$sources/$driver.c" "$sources/Makefile" "$sources/dkms.conf" "$sources/dkms-build.sh"
    if [[ -d "$sources" ]]; then rmdir -- "$sources"; fi
    rm -f -- "$conf/driver" "$unit_path" "$rules" "$autostart" "$libexec"
    systemctl daemon-reload
    udevadm control --reload-rules
}

case ${1:-} in
    remove)
        if [[ -f "$conf/driver" ]]; then
            driver=$(head -n 1 "$conf/driver")
            case "$driver" in xpad|xbelite2) remove_patch "$driver" ;; *) exit 1 ;; esac
        fi
        exit 0
        ;;
    install) [[ $# == 4 ]] ;;
    *) exit 1 ;;
esac

driver=$2
source=$3
owner=$4
case "$driver" in xpad|xbelite2) ;; *) exit 1 ;; esac
[[ "$owner" =~ ^[0-9]+$ && "$owner" != 0 ]]
if ! command -v dkms >/dev/null || ! modinfo "$driver" >/dev/null 2>&1; then
    echo "Install DKMS, the matching kernel headers and the original $driver module first." >&2
    exit 1
fi
package="xbelite-signalrgb-$driver/1.0.0"
module="xbelite_signalrgb_$driver"
sources="/usr/src/xbelite-signalrgb-$driver-1.0.0"
stage=$(mktemp -d)
cleanup() {
    local result=$?
    if (( result != 0 )); then
        if [[ ${installed:-} == started ]]; then
            remove_patch "$driver" || true
        fi
        echo "Linux lighting installation failed. Please create an issue at $issue with the kernel version and build output." >&2
    fi
    rm -rf -- "$stage"
}
trap cleanup EXIT

cp -- "$source" "$stage/$driver.c"
patch --batch --fuzz=0 -d "$stage" -p1 < "$base/patches/$driver.patch"
# Only the guard loads the private module. The distro driver retains hotplug aliases.
sed -i '/^[[:space:]]*MODULE_DEVICE_TABLE(/d' "$stage/$driver.c"
printf 'obj-m := %s.o\n%s-y := %s.o\n' "$module" "$module" "$driver" > "$stage/Makefile"
cat > "$stage/dkms.conf" <<CONF
PACKAGE_NAME="xbelite-signalrgb-$driver"
PACKAGE_VERSION="1.0.0"
BUILT_MODULE_NAME[0]="$module"
DEST_MODULE_LOCATION[0]="/updates/dkms"
AUTOINSTALL="yes"
NO_WEAK_MODULES="yes"
MAKE[0]="./dkms-build.sh \"\$kernel_source_dir\" $driver"
CONF

if [[ -f "$conf/driver" ]]; then
    bash "$0" remove
fi
installed=started
install -d "$sources" "$conf"
install -m644 "$stage/$driver.c" "$stage/Makefile" "$stage/dkms.conf" "$sources/"
install -m755 "$base/dkms-build.sh" "$sources/"
dkms add "$package"
dkms install "$package" -k "$kernel"

# Migrate the old per-kernel override while retaining the packaged driver.
if [[ -e "/etc/depmod.d/xbelite-signalrgb-$driver-$kernel.conf" ]]; then
    rm -f -- "/etc/depmod.d/xbelite-signalrgb-$driver-$kernel.conf" \
        "/lib/modules/$kernel/updates/xbelite-signalrgb/$driver.ko"
    depmod "$kernel"
fi

printf '%s\n' "$driver" "$owner" > "$conf/driver"
install -Dm755 "$base/driver-guard.sh" "$libexec"
install -Dm644 "$base/xbelite-signalrgb-guard.service" "$unit_path"
install -Dm644 "$base/xbelite-signalrgb-fallback.desktop" "$autostart"
cat > "$rules" <<RULES
SUBSYSTEM=="hidraw", KERNELS=="0003:045E:0B00.*", OWNER="$owner", MODE="0600"
SUBSYSTEM=="misc", KERNEL=="xbelite2-[0-9]*", OWNER="$owner", MODE="0600"
ACTION=="add", SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ATTR{idVendor}=="045e", ATTR{idProduct}=="0b00", TAG+="systemd", ENV{SYSTEMD_WANTS}+="xbelite-signalrgb-guard.service"
RULES
udevadm control --reload-rules
systemctl daemon-reload
"$libexec" activate
systemctl enable "$unit"
