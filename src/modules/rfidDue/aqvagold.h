/**
 * @file aqvagold.h
 * @author Luca Moretti
 * @version 0.1
 * @date 2026-12-12
 */
#ifndef BRUCE_AQVAGOLD_H
#define BRUCE_AQVAGOLD_H

#include "modules/rfid/PN532.h"

class Aqvagold {
public:
    Aqvagold() = default;
    ~Aqvagold();

    Aqvagold(const Aqvagold &) = delete;
    Aqvagold &operator=(const Aqvagold &) = delete;

    void run();

private:
    enum class State { IDLE_MODE, READ_TAG_MODE, SET_CREDIT_MODE, ADD_CREDIT_MODE };

    PN532 nfc_{PN532::CONNECTION_TYPE::I2C};
    State current_state_ = State::IDLE_MODE;
    bool screen_drawn_ = false;

    bool load_aqvagold_keys();
    bool read_credit_block(uint8_t *buffer);
    bool prepare_credit_block(uint8_t *buffer);
    void event_loop();
    void display_banner();
    void select_state();
    void set_state(State state);
    void read_tag();
    void change_credit(bool add);
    void write_credit_block(uint8_t *buffer, uint16_t credit_units);
    void show_main_menu();
};

void startAqvagold();

#endif
