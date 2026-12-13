#include "psu_link.h"

uint16_t psu_link_crc16(const uint8_t *data, int len)
{
    uint16_t crc = 0xFFFFu;
    for (int i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            if (crc & 1u) {
                crc = (uint16_t)((crc >> 1) ^ 0xA001u);
            } else {
                crc >>= 1;
            }
        }
    }
    return crc;
}

int psu_link_pack(const psu_link_msg_t *msg, uint8_t out[PSU_LINK_FRAME_BYTES])
{
    out[0] = PSU_LINK_SYNC;
    out[1] = msg->src;
    out[2] = msg->seq;
    out[3] = (uint8_t)(msg->flags & 0xFFu);
    out[4] = (uint8_t)((msg->flags >> 8) & 0xFFu);
    out[5] = (uint8_t)(msg->vbus_dV & 0xFFu);
    out[6] = (uint8_t)((msg->vbus_dV >> 8) & 0xFFu);
    out[7] = (uint8_t)(msg->value & 0xFFu);
    out[8] = (uint8_t)((msg->value >> 8) & 0xFFu);
    out[9] = (uint8_t)(msg->current_cA & 0xFFu);
    out[10] = (uint8_t)((msg->current_cA >> 8) & 0xFFu);
    uint16_t crc = psu_link_crc16(&out[1], 10);
    out[11] = (uint8_t)(crc & 0xFFu);
    out[12] = (uint8_t)((crc >> 8) & 0xFFu);
    return PSU_LINK_FRAME_BYTES;
}

bool psu_link_unpack(const uint8_t frame[PSU_LINK_FRAME_BYTES], psu_link_msg_t *msg)
{
    if (frame[0] != PSU_LINK_SYNC) {
        return false;
    }
    uint16_t crc = (uint16_t)(frame[11] | ((uint16_t)frame[12] << 8));
    if (crc != psu_link_crc16(&frame[1], 10)) {
        return false;
    }
    msg->src = frame[1];
    msg->seq = frame[2];
    msg->flags = (uint16_t)(frame[3] | ((uint16_t)frame[4] << 8));
    msg->vbus_dV = (uint16_t)(frame[5] | ((uint16_t)frame[6] << 8));
    msg->value = (uint16_t)(frame[7] | ((uint16_t)frame[8] << 8));
    msg->current_cA = (uint16_t)(frame[9] | ((uint16_t)frame[10] << 8));
    return true;
}

void psu_link_parser_init(psu_link_parser_t *p)
{
    p->n = 0;
    p->hunt = true;
}

bool psu_link_parser_byte(psu_link_parser_t *p, uint8_t byte, psu_link_msg_t *msg)
{
    if (p->hunt) {
        if (byte != PSU_LINK_SYNC) {
            return false;
        }
        p->hunt = false;
        p->buf[0] = byte;
        p->n = 1;
        return false;
    }
    p->buf[p->n++] = byte;
    if (p->n < PSU_LINK_FRAME_BYTES) {
        return false;
    }
    p->n = 0;
    p->hunt = true;
    if (!psu_link_unpack(p->buf, msg)) {
        /* 失步时从本字节重新找同步，避免把 CRC 里的 0xA5 吃掉后永久错位。 */
        if (byte == PSU_LINK_SYNC) {
            p->hunt = false;
            p->buf[0] = byte;
            p->n = 1;
        }
        return false;
    }
    return true;
}
