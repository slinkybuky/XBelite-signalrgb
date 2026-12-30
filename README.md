# Xbox Elite Series 2 — SignalRGB

## Why the original plugin breaks controller input

The wired controller (045e:0b00) exposes its gamepad input and RGB output on the same USB interface. SignalRGB's rawusb transport claims that interface, displacing the Linux gamepad driver. Changing the endpoint or adding permissions does not resolve interface ownership.

## Experimental Linux replacement

The network plugin sends RGB values to a loopback-only Python bridge. The bridge writes lighting packets through the existing xbelite2 kernel driver rather than claiming USB itself. Python uses only its standard library. No additional udev rules are installed by this project.

The bridge currently requires the xbelite2 driver and its /dev/xbelite2 interface. USB is the only supported transport. Bluetooth and Windows are not implemented by this replacement.

## Safety and validation status

Do not enable the service on an unpatched xbelite2 0.9.7 driver. Its misc_write implementation can race with USB disconnect and access freed driver state. The bridge cannot correct this kernel-side lifetime bug. The driver must be fixed and tested before live RGB streaming is enabled.

The systemd service is provided for development but is not yet validated on hardware. Remove or disable any cached copy of the original rawusb plugin before testing the replacement. Existing driver-specific udev rules are not installed or removed by this project.

Run the initial unit tests with `python3 -B -m unittest -v`.
