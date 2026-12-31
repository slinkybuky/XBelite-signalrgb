#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 1 ]]; then
    echo "Usage: $0 OUTPUT.run" >&2
    exit 1
fi

repo=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
output=$1
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

tar -C "$repo" -czf "$work/payload.tar.gz" \
    install-linux.sh uninstall-linux.sh 'XBOX Elite Wireless Controller Series 2.js' \
    linux/dkms-build.sh linux/driver-guard.sh linux/manage-driver.sh \
    linux/xbelite-signalrgb-fallback.desktop linux/xbelite-signalrgb-guard.service \
    linux/patches

cat > "$work/installer.run" <<'HEADER'
#!/usr/bin/env bash
set -euo pipefail

case ${1:-} in
    -h|--help|'')
        printf '%s\n' \
            "Install: bash $0 {--xpad-source|--xbelite2-source} DRIVER_SOURCE [PLUGINS_FOLDER]" \
            "Uninstall: bash $0 --uninstall [PLUGINS_FOLDER]"
        exit 0
        ;;
    --uninstall)
        entry=uninstall-linux.sh
        shift
        ;;
    --xpad-source|--xbelite2-source)
        entry=install-linux.sh
        ;;
    *)
        printf 'Unknown option: %s. Run with --help for usage.\n' "$1" >&2
        exit 2
        ;;
esac

work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
if ! base64 -d <<'XBELITE_PAYLOAD' | tar -xz -C "$work"; then
HEADER
base64 "$work/payload.tar.gz" >> "$work/installer.run"
cat >> "$work/installer.run" <<'FOOTER'
XBELITE_PAYLOAD
    echo "The installer could not unpack its payload. Download it again." >&2
    exit 1
fi

bash "$work/$entry" "$@"
FOOTER

install -m755 "$work/installer.run" "$output"
