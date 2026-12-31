// HID feature report exposed by the patched Linux drivers: ID, mode, R, G, B.
const RGB_REPORT_ID = 1;
const PREVIEW_COLOR = 0;
const RESTORE_PROFILE_COLOR = 1;
const COLOR_REFRESH_MS = 500;

let lastColor;
let refreshAt;

export function Name() {
    return "XBOX Elite Wireless Controller Series 2";
}

export function Publisher() {
    return "slinkybuky";
}

export function VendorId() {
    return 0x045e;
}

export function ProductId() {
    return 0x0b00;
}

export function Type() {
    return "hid";
}

export function ImageUrl() {
    return "https://raw.githubusercontent.com/slinkybuky/XBelite-signalrgb/main/XBOX_Elite_Wireless_Controller_Series_2.png";
}

export function Size() {
    return [1, 1];
}

export function LedNames() {
    return ["Xbox Button"];
}

export function LedPositions() {
    return [[0, 0]];
}

export function Validate(endpoint) {
    return endpoint.usage_page === 0xff00 && endpoint.usage === 1;
}

export function Initialize() {
    lastColor = undefined;
    refreshAt = 0;
}

export function Render() {
    const [red, green, blue] = device.color(0, 0);
    const color = red * 65536 + green * 256 + blue;
    // Profile changes can replace the preview even when the canvas stays static.
    const now = Date.now();
    if (color !== lastColor || now >= refreshAt) {
        const report = [RGB_REPORT_ID, PREVIEW_COLOR, red, green, blue];
        device.send_report(report, report.length);
        lastColor = color;
        refreshAt = now + COLOR_REFRESH_MS;
    }
}

export function Shutdown() {
    const report = [RGB_REPORT_ID, RESTORE_PROFILE_COLOR, 0, 0, 0];
    device.send_report(report, report.length);
}
