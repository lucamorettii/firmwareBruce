/**
 * @file stoBene.h
 * @author Luca Moretti
 * @version 0.1
 * @date 2026-12-12
 */
#ifndef BRUCE_STOBENE_H
#define BRUCE_STOBENE_H

#include "modules/rfid/PN532.h"

class StoBene {
public:
    StoBene() = default;
    ~StoBene();

    StoBene(const StoBene &) = delete;
    StoBene &operator=(const StoBene &) = delete;

    void run();

private:
    enum class State { IDLE_MODE, READ_TAG_MODE, SET_CREDIT_MODE, ADD_CREDIT_MODE };

    PN532 nfc_{PN532::CONNECTION_TYPE::I2C};
    State current_state_ = State::IDLE_MODE;
    bool screen_drawn_ = false;

    bool load_stobene_keys();
    bool read_credit_blocks(uint8_t *credit_buffer, uint8_t *previous_buffer);
    bool prepare_credit_blocks(uint8_t *credit_buffer, uint8_t *previous_buffer);
    void event_loop();
    void display_banner();
    void select_state();
    void set_state(State state);
    void read_tag();
    void change_credit(bool add);
    void write_credit_blocks(uint8_t *credit_buffer, uint8_t *previous_buffer, uint16_t credit_cents);
    void show_main_menu();
};

void startStoBene();

#endif
