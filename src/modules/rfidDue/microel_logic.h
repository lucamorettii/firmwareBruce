/**
 * @file microel_logic.h
 * @author Luca Moretti
 * @version 0.1
 * @date 2026-12-12
 */
#ifndef MICROEL_LOGIC_H
#define MICROEL_LOGIC_H

#include "modules/rfid/PN532.h"

struct MicroelBlock {
    uint16_t operation_number;
    uint16_t total_credit;
    uint8_t deposit;
    uint16_t credit;
    uint32_t transaction_date;
    uint16_t loyalty_points;
    uint16_t last_operation_amount;
    uint8_t checksum;
};

extern MicroelBlock microel_blocks[3];

void microel_encode_block(const MicroelBlock &block, uint8_t output[16]);
bool microel_read_tag(MicroelBlock *blocks, PN532 *reader);
String microel_get_current_credit(const MicroelBlock *blocks);
String microel_get_keys_string(const MicroelBlock *blocks);
String microel_get_info_string(const MicroelBlock *blocks);
bool microel_set_cents(MicroelBlock *blocks, uint16_t cents);
bool microel_write_modified_blocks(const MicroelBlock *blocks, PN532 *reader);

#endif
