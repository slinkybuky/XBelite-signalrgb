import { udp } from "@SignalRGB/udp";

const HOST = "127.0.0.1";
const PORT = 48732;
const ID = "xbelite2-local";
let socket;
let lastColor = "";
let lastSent = 0;

export function Name() {
    return "XBOX Elite Wireless Controller Series 2";
}

export function Publisher() {
    return "slinkybuky";
}

export function ImageUrl() {
    return "https://raw.githubusercontent.com/slinkybuky/XBelite-signalrgb/main/XBOX_Elite_Wireless_Controller_Series_2.png";
}

export function Type() {
    return "network";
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

export function DiscoveryService() {
    this.Initialize = function() {
        const local = { id: ID, ip: HOST, port: PORT, name: Name() };
        if (service.getController(ID) === undefined) {
            service.addController(local);
        }
        const registered = service.getController(ID);
        if (registered) service.announceController(registered);
    };
    this.Update = function() {};
    this.Shutdown = function() {};
}

export function Initialize() {
    socket = udp.createSocket();
    socket.connect(HOST, PORT);
    lastColor = "";
    lastSent = 0;
}

export function Render() {
    if (!socket) return;
    const color = device.color(0, 0);
    const key = color.slice(0, 3).join(",");
    const now = Date.now();
    if (now - lastSent < 33) return;
    if (key === lastColor && now - lastSent < 1000) return;
    socket.send([1, color[0], color[1], color[2]]);
    lastColor = key;
    lastSent = now;
}

export function Shutdown() {
    if (!socket) return;
    socket.send([0]);
    socket.close();
    socket = undefined;
}
