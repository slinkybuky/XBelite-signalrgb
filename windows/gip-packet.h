#ifndef XBELITE_GIP_PACKET_H
#define XBELITE_GIP_PACKET_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum { GIP_HEADER_SIZE = 20 };

/* XboxGIP wraps the GIP command in a Windows-specific header. */
static uint64_t elite_hello_id(const uint8_t *packet, size_t length)
{
    if (length < GIP_HEADER_SIZE + 12 || packet[8] != 0x02 ||
        (packet[9] & 0x0f) != 0)
        return 0;

    uint32_t payload_length = (uint32_t)packet[12] |
        ((uint32_t)packet[13] << 8) | ((uint32_t)packet[14] << 16) |
        ((uint32_t)packet[15] << 24);
    if (payload_length < 12 || payload_length > length - GIP_HEADER_SIZE)
        return 0;

    const uint8_t *ids = packet + GIP_HEADER_SIZE + 8;
    if (ids[0] != 0x5e || ids[1] != 0x04 || ids[2] != 0x00 || ids[3] != 0x0b)
        return 0;

    uint64_t id = 0;
    for (unsigned i = 0; i < 8; i++)
        id |= (uint64_t)packet[i] << (i * 8);
    return id;
}

static void make_gip_packet(uint8_t *packet, uint64_t id, uint8_t command,
                            uint8_t flags, uint8_t sequence,
                            const uint8_t *payload, uint8_t length)
{
    memset(packet, 0, GIP_HEADER_SIZE);
    for (unsigned i = 0; i < 8; i++)
        packet[i] = (uint8_t)(id >> (i * 8));
    packet[8] = command;
    packet[9] = flags;
    packet[10] = sequence;
    packet[12] = length;
    memcpy(packet + GIP_HEADER_SIZE, payload, length);
}

#endif
