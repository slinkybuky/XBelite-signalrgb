import udp from "@SignalRGB/udp";

const HOST = "127.0.0.1";
const PORT = 47652;
const ID = "xbelite2-usb";
let socket;

export function Name() {
    return "XBOX Elite Wireless Controller Series 2";
}

export function Publisher() {
    return "slinkybuky";
}

export function Type() {
    return "network";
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

export function Initialize() {
    socket = udp.createSocket();
}

export function Render() {
    socket.write(device.color(0, 0), HOST, PORT);
}

export function Shutdown() {
    if (socket) {
        socket.write("restore", HOST, PORT);
        socket.close();
        socket = undefined;
    }
}

export function DiscoveryService() {
    const controller = { id: ID, ip: HOST, port: PORT, name: Name() };
    this.IconUrl = ImageUrl();
    this.Initialize = function() {
        service.addController(controller);
    };

    this.Update = function() {
        if (!this.announced) {
            service.announceController(controller);
            this.announced = true;
        }
    };

    this.Shutdown = function() {};
}
