/**
 * @file microel_logic.cpp
 * @author Luca Moretti
 * @version 0.1
 * @date 2026-12-12
 */
#include "microel_logic.h"
#include "core/mykeyboard.h"

namespace {
constexpr uint16_t PREVIOUS_CREDIT_OFFSET_CENTS = 200;

uint8_t tag_uid[8];
uint8_t tag_uid_length;
uint8_t key_material[6];
uint8_t key_a[6];
uint8_t key_b[6];

uint8_t calculate_checksum(const uint8_t data[16]) {
    uint16_t sum = 0x21;
    for (uint8_t i = 0; i < 15; ++i) sum += data[i];
    return static_cast<uint8_t>(sum % 256);
}

void calculate_key_material() {
    const uint8_t xor_key[6] = {0x01, 0x92, 0xA7, 0x75, 0x2B, 0xF9};
    uint16_t uid_sum = 0;
    for (uint8_t i = 0; i < tag_uid_length; ++i) uid_sum += tag_uid[i];
    int value = uid_sum % 256;
    if (value % 2 == 1) value += 2;

    for (uint8_t i = 0; i < 6; ++i) key_material[i] = static_cast<uint8_t>(value ^ xor_key[i]);
}

void generate_key_a() {
    calculate_key_material();
    const uint8_t first_nibble = (key_material[0] >> 4) & 0x0F;

    if (first_nibble == 0x2 || first_nibble == 0x3 || first_nibble == 0xA || first_nibble == 0xB) {
        for (uint8_t i = 0; i < 6; ++i) key_a[i] = 0x40 ^ key_material[i];
    } else if (first_nibble == 0x6 || first_nibble == 0x7 || first_nibble == 0xE || first_nibble == 0xF) {
        for (uint8_t i = 0; i < 6; ++i) key_a[i] = 0xC0 ^ key_material[i];
    } else {
        for (uint8_t i = 0; i < 6; ++i) key_a[i] = key_material[i];
    }
}

void generate_key_b() {
    for (uint8_t i = 0; i < 6; ++i) key_b[i] = 0xFF ^ key_a[i];
}

void decode_block(MicroelBlock &block, const uint8_t data[16]) {
    block.operation_number = static_cast<uint16_t>(data[0]) | (static_cast<uint16_t>(data[1]) << 8);
    block.total_credit = static_cast<uint16_t>(data[2]) | (static_cast<uint16_t>(data[3]) << 8);
    block.deposit = data[4];
    block.credit = static_cast<uint16_t>(data[5]) | (static_cast<uint16_t>(data[6]) << 8);
    block.transaction_date = static_cast<uint32_t>(data[7]) | (static_cast<uint32_t>(data[8]) << 8) |
                             (static_cast<uint32_t>(data[9]) << 16) | (static_cast<uint32_t>(data[10]) << 24);
    block.loyalty_points = static_cast<uint16_t>(data[11]) | (static_cast<uint16_t>(data[12]) << 8);
    block.last_operation_amount = static_cast<uint16_t>(data[13]) | (static_cast<uint16_t>(data[14]) << 8);
    block.checksum = data[15];
}

String format_credit(uint16_t cents) {
    String result = String(cents / 100) + ".";
    if (cents % 100 < 10) result += "0";
    result += String(cents % 100) + " euro";
    return result;
}

String format_hex_bytes(const uint8_t *bytes, uint8_t length) {
    String result;
    for (uint8_t i = 0; i < length; ++i) {
        if (bytes[i] < 0x10) result += "0";
        result += String(bytes[i], HEX);
        if (i + 1 < length) result += " ";
    }
    result.toUpperCase();
    return result;
}

String format_uid() { return format_hex_bytes(tag_uid, tag_uid_length); }

String format_keys_info() {
    return "UID (" + String(tag_uid_length) + " byte): " + format_uid() +
           "\nKey A: " + format_hex_bytes(key_a, 6) + "\nKey B: " + format_hex_bytes(key_b, 6);
}
} // namespace

MicroelBlock microel_blocks[3];

void microel_encode_block(const MicroelBlock &block, uint8_t output[16]) {
    output[0] = static_cast<uint8_t>(block.operation_number & 0xFF);
    output[1] = static_cast<uint8_t>(block.operation_number >> 8);
    output[2] = static_cast<uint8_t>(block.total_credit & 0xFF);
    output[3] = static_cast<uint8_t>(block.total_credit >> 8);
    output[4] = block.deposit;
    output[5] = static_cast<uint8_t>(block.credit & 0xFF);
    output[6] = static_cast<uint8_t>(block.credit >> 8);
    output[7] = static_cast<uint8_t>(block.transaction_date & 0xFF);
    output[8] = static_cast<uint8_t>((block.transaction_date >> 8) & 0xFF);
    output[9] = static_cast<uint8_t>((block.transaction_date >> 16) & 0xFF);
    output[10] = static_cast<uint8_t>((block.transaction_date >> 24) & 0xFF);
    output[11] = static_cast<uint8_t>(block.loyalty_points & 0xFF);
    output[12] = static_cast<uint8_t>(block.loyalty_points >> 8);
    output[13] = static_cast<uint8_t>(block.last_operation_amount & 0xFF);
    output[14] = static_cast<uint8_t>(block.last_operation_amount >> 8);
    output[15] = calculate_checksum(output);
}

bool microel_read_tag(MicroelBlock *blocks, PN532 *reader) {
    if (reader == nullptr || blocks == nullptr) {
        tag_uid_length = 0;
        return false;
    }

    tag_uid_length = 0;
    const uint32_t read_start = millis();
    while (millis() - read_start < 5000) {
        if (check(EscPress)) {
            returnToMenu = true;
            return false;
        }

        if (reader->nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, tag_uid, &tag_uid_length, 100)) break;
        delay(10);
    }

    if (tag_uid_length == 0) return false;
    if (tag_uid_length > sizeof(tag_uid)) {
        tag_uid_length = 0;
        return false;
    }

    generate_key_a();
    generate_key_b();

    bool authenticated = reader->nfc.mifareclassic_AuthenticateBlock(tag_uid, tag_uid_length, 4, 0, key_a);
    if (!authenticated) {
        authenticated = reader->nfc.mifareclassic_AuthenticateBlock(tag_uid, tag_uid_length, 4, 1, key_b);
    }
    if (!authenticated) return false;

    const uint8_t first_block = 4;
    uint8_t data[16];
    for (uint8_t i = 0; i < 3; ++i) {
        if (!reader->nfc.mifareclassic_ReadDataBlock(first_block + i, data)) return false;
        decode_block(blocks[i], data);
    }

    return true;
}

String microel_get_current_credit(const MicroelBlock *blocks) {
    if (blocks == nullptr) return "No data available";
    return format_credit(blocks[0].credit);
}

String microel_get_info_string(const MicroelBlock *blocks) {
    if (blocks == nullptr) return "No data available";

    return format_keys_info() + "\nCurrent credit: " + microel_get_current_credit(blocks) +
           "\nPrevious credit: " + format_credit(blocks[1].credit);
}

String microel_get_keys_string(const MicroelBlock *blocks) {
    if (blocks == nullptr) return "No data available";
    return format_keys_info();
}

bool microel_set_cents(MicroelBlock *blocks, uint16_t cents) {
    if (blocks == nullptr) return false;
    if (cents < PREVIOUS_CREDIT_OFFSET_CENTS) return false;

    const uint32_t transaction_date = 0xD25E501A;
    const uint16_t amount = cents > blocks[0].credit ? cents - blocks[0].credit : cents;

    blocks[1] = blocks[0];
    blocks[1].credit = cents - PREVIOUS_CREDIT_OFFSET_CENTS;

    blocks[0].operation_number++;
    blocks[0].total_credit += amount;
    blocks[0].credit = cents;
    blocks[0].transaction_date = transaction_date;
    blocks[0].last_operation_amount = amount;

    blocks[2] = blocks[0];

    return true;
}

bool microel_write_modified_blocks(const MicroelBlock *blocks, PN532 *reader) {
    if (reader == nullptr || blocks == nullptr) return false;

    uint8_t block_data[16];
    const uint8_t block_numbers[] = {4, 5, 6};

    for (uint8_t i = 0; i < 3; ++i) {
        microel_encode_block(blocks[i], block_data);
        if (!reader->nfc.mifareclassic_WriteDataBlock(block_numbers[i], block_data)) return false;
    }

    return true;
}
