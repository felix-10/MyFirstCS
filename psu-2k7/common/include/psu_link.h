#pragma once

#include <stdbool.h>
#include <stdint.h>

/* PFC 与 LLC 两颗 STM32G474 之间的 USART 帧，1 kHz 足够做功率前馈。
 * 字节序小端。CRC-16/MODBUS，覆盖 sync 之后、CRC 之前的全部字节。 */

#define PSU_LINK_SYNC 0xA5u
#define PSU_LINK_SRC_PFC 1u
#define PSU_LINK_SRC_LLC 2u

#define PSU_LINK_F_BUS_OK 0x0001u
#define PSU_LINK_F_FAULT 0x0002u
#define PSU_LINK_F_AC_MODE 0x0004u
#define PSU_LINK_F_RUN 0x0008u
#define PSU_LINK_F_PHASE_SHED 0x0010u
#define PSU_LINK_F_BURST 0x0020u

typedef struct {
    uint8_t src;
    uint8_t seq;
    uint16_t flags;
    uint16_t vbus_dV;   /* 0.1 V */
    uint16_t value;     /* PFC: 输入电压 0.1 V；LLC: 母线取电功率估计 W */
    uint16_t current_cA; /* 0.01 A。PFC 为输入电流，LLC 为 12 V 输出电流 */
} psu_link_msg_t;

enum { PSU_LINK_FRAME_BYTES = 13 };

uint16_t psu_link_crc16(const uint8_t *data, int len);
int psu_link_pack(const psu_link_msg_t *msg, uint8_t out[PSU_LINK_FRAME_BYTES]);
bool psu_link_unpack(const uint8_t frame[PSU_LINK_FRAME_BYTES], psu_link_msg_t *msg);

typedef struct {
    uint8_t buf[PSU_LINK_FRAME_BYTES];
    int n;
    bool hunt;
} psu_link_parser_t;

void psu_link_parser_init(psu_link_parser_t *p);
/* 喂入一个字节。拼出一帧合法报文时返回 true。 */
bool psu_link_parser_byte(psu_link_parser_t *p, uint8_t byte, psu_link_msg_t *msg);
