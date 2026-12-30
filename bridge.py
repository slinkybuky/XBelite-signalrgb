#!/usr/bin/env python3
"""Forward local SignalRGB colors through the existing xbelite2 driver."""
import logging
import os
import socket
import time

HOST = '127.0.0.1'
PORT = 48732
DEVICE = '/dev/xbelite2'
INIT = bytes([0x4d, 0x10, 0x01, 0x01, 0x03])
OFF = bytes([0x0e, 0x00, 0x03, 0x05, 0x01, 0x00, 0, 0, 0])


def write_packet(fd, packet):
    if os.write(fd, packet) != len(packet):
        raise OSError('Incomplete controller packet')


def main():
    logging.basicConfig(level=logging.INFO)
    identity = None
    last_color = None
    last_write = 0.0
    last_error = 0.0
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as server:
        server.bind((HOST, PORT))
        logging.info('Listening on %s:%s', HOST, PORT)
        while True:
            data, _ = server.recvfrom(64)
            if data != b'\x00' and not (len(data) == 4 and data[0] == 1):
                continue
            now = time.monotonic()
            if data != b'\x00' and now - last_write < 0.03:
                continue
            fd = None
            try:
                fd = os.open(DEVICE, os.O_WRONLY | os.O_CLOEXEC | os.O_NOFOLLOW)
                stat = os.fstat(fd)
                current = (stat.st_dev, stat.st_ino, stat.st_rdev)
                if current != identity:
                    write_packet(fd, INIT)
                    identity = current
                    last_color = None
                if data == b'\x00':
                    write_packet(fd, OFF)
                    last_color = None
                    identity = None
                elif data != last_color or now - last_write >= 1:
                    write_packet(fd, bytes([0x0e, 0, 2, 5, 0, 0]) + data[1:])
                    last_color = data
                    last_write = now
            except OSError as exc:
                identity = None
                last_color = None
                if now - last_error >= 5:
                    logging.warning('Controller unavailable: %s', exc)
                    last_error = now
            finally:
                if fd is not None:
                    os.close(fd)


if __name__ == '__main__':
    main()
