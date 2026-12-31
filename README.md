# Xbox Elite Series 2 lighting for SignalRGB

The plugin controls the Xbox button on a wired Elite Series 2 (`045e:0b00`) on
Linux. Patched `xpad` and `xbelite2` accept color reports directly from SignalRGB.
The Windows preview uses a separate network plugin and native helper.

## Linux release installer

Download `XBelite-SignalRGB-Linux.run` from the release and run it with Bash.
It unpacks itself and uses the same driver source options as `install-linux.sh`
below. For example:

```sh
bash XBelite-SignalRGB-Linux.run --xpad-source /path/to/drivers/input/joystick/xpad.c
```

Keep the file if you want to use it to uninstall:

```sh
bash XBelite-SignalRGB-Linux.run --uninstall
```

## Direct HID with patched xpad

On a system using `xpad` as a module, install DKMS, the running kernel's headers, and its build tools,
then supply the matching kernel source file:

```sh
./install-linux.sh --xpad-source /path/to/drivers/input/joystick/xpad.c
```

The installer registers a separate, device-specific module with DKMS and
checks that it exposes both gamepad input and HID lighting. Patched `xpad`
mode expects the stock `xpad` driver to normally own the controller. Remove
any competing configuration that blacklists it before switching modes.
If kernel module signatures are enforced, the DKMS signing key must be trusted.

The patched driver creates a HID feature-report device for SignalRGB and queues
lighting through its normal USB output path. SignalRGB refreshes the live color
while a static effect is active so the color can recover after a profile switch.
This mode installs no background
service. If switching from the bridge, the installer disables and removes its
user service and executable.

## Direct HID with patched xbelite2

With DKMS, the running kernel's headers, and the toolchain installed, run the installer
with the matching [xbelite2](https://github.com/lemonxah/xbelite2) driver source.
The patch targets the 0.9.7 source.

```sh
./install-linux.sh --xbelite2-source /usr/src/xbelite2-dkms-0.9.7/xbelite2.c
```

Each wired Elite Series 2
(`045e:0b00`) gets its own gamepad input and HID lighting device. The extra
HID device is USB-only. The first USB configuration device retains
`/dev/xbelite2`; additional devices use `/dev/xbelite2-1` and higher suffixes.
The original driver remains installed as the fallback.

## Driver updates and recovery

DKMS rebuilds the registered driver source when new kernel headers are installed.
The installer keeps the original distro module in place. A systemd one-shot
checks the patched module at boot and when a wired Elite Series 2 is connected.
A failed activation uninstalls the patch for that kernel and reloads the
original driver. A build failure leaves the original module available. The
failure notice includes the [GitHub issue form](https://github.com/slinkybuky/XBelite-signalrgb/issues/new)
and the service log command. Desktop notifications use `notify-send` when available.

A newer kernel can require changes to the driver patch. DKMS doesn't download
or rewrite driver patches. To try an updated patch on a kernel that hit the
fallback, rerun the installer with supported driver source.

## Plugin location

On Linux the installer copies `XBOX Elite Wireless Controller Series 2.js`
to `WhirlwindFX/Plugins` inside your XDG Documents directory, normally
`~/Documents/WhirlwindFX/Plugins/`. Pass a different plugins folder as the
final installer argument to override it.

On Windows the installer defaults to `WhirlwindFX\Plugins` inside your Windows
Documents folder. Choose a different folder on the setup page if SignalRGB
uses a custom location.

## Uninstall on Linux

Run `./uninstall-linux.sh` as the desktop user and restart SignalRGB. The script
removes the plugin and its compiled copy, and also cleans up files from older
Linux bridge installations.
It leaves the distribution drivers installed and removes any patched driver
override installed by this project. If you used a custom plugins folder
with an older installer, pass that folder as the first argument.

## Windows preview

The Windows 10/11 x64 preview uses one wired Elite Series 2 and a native helper
that starts at login. Windows Settings can uninstall the helper, startup entry,
and plugin.

The helper uses the stock Windows Xbox driver through `XboxGIP` and accepts
colors on loopback. [xbledctl](https://github.com/Leclowndu93150/xbledctl)
demonstrates that this interface can send LED brightness commands while
gamepad input continues. The preview attempts Elite Series 2 RGB commands
only after verifying the device identity.

The installer and helper have been smoke-tested under Wine. Live RGB,
controller detection through XboxGIP, and concurrent gameplay still need
verification on a real Windows PC. The preview expects a single wired
controller. Linux direct HID mode continues to use the patched kernel driver
without a running helper.

## Repository layout

- The main `XBOX Elite Wireless Controller Series 2.js` file is the Linux direct HID plugin.
- `linux/` holds the DKMS setup, rollback guard, and both driver patches.
- `windows/` holds the preview installer, native helper, and its network plugin.

## GitHub Actions

**Build installers** and **Release installers** both offer Linux and Windows
checkboxes, enabled by default. The release workflow attaches the selected
installer packages to a version tag. It runs for pushed `v*` tags or can be
started manually with a version like `v1.0`. If the tag already exists, the
workflow builds that tagged commit. Otherwise, it builds the selected branch's
commit and creates the tag after the selected builds pass.
