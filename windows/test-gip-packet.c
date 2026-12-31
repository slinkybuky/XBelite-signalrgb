#include <assert.h>
#include "gip-packet.h"

int main(void)
{
    const uint64_t id = UINT64_C(0x8877665544332211);
    const uint8_t hello[] = {0, 0, 0, 0, 0, 0, 0, 0, 0x5e, 0x04, 0x00, 0x0b};
    uint8_t packet[GIP_HEADER_SIZE + sizeof(hello)];

    make_gip_packet(packet, id, 0x02, 0x20, 1, hello, sizeof(hello));
    assert(elite_hello_id(packet, sizeof(packet)) == id);
    assert(elite_hello_id(packet, sizeof(packet) - 1) == 0);
    packet[30] = 0x12; /* Standard Xbox controller PID 0x0b12. */
    assert(elite_hello_id(packet, sizeof(packet)) == 0);
    packet[30] = 0;
    packet[9] = 0x21; /* Secondary accessory. */
    assert(elite_hello_id(packet, sizeof(packet)) == 0);
    packet[9] = 0x20;
    packet[13] = 1; /* Invalid payload size. */
    assert(elite_hello_id(packet, sizeof(packet)) == 0);

    const uint8_t color[] = {0, 0, 0x22, 0x44, 0x66};
    const uint8_t expected[] = {
        0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88,
        0x0e, 0x00, 0x03, 0x00, 0x05, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x22, 0x44, 0x66,
    };
    make_gip_packet(packet, id, 0x0e, 0, 3, color, sizeof(color));
    assert(memcmp(packet, expected, sizeof(expected)) == 0);
    return 0;
}
