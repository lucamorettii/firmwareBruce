/**
 * @file microel.h
 * @author Luca Moretti
 * @version 0.1
 * @date 2026-12-12
 */
#ifndef BRUCE_MICROEL_H
#define BRUCE_MICROEL_H

#include "modules/rfid/PN532.h"

class Microel {
public:
    Microel() = default;
    ~Microel();

    Microel(const Microel &) = delete;
    Microel &operator=(const Microel &) = delete;

    void run();

private:
    enum class State { IDLE_MODE, READ_TAG_MODE, SET_CREDIT_MODE, ADD_CREDIT_MODE, CALCULATE_KEYS_MODE };

    PN532 nfc_{PN532::CONNECTION_TYPE::I2C};
    State current_state_ = State::IDLE_MODE;
    bool screen_drawn_ = false;

    bool prepare_tag();
    void event_loop();
    void display_banner();
    void select_state();
    void set_state(State state);
    void read_tag();
    void change_credit(bool add);
    void calculate_keys_tag();
    void show_main_menu();
};

void startMicroel();

#endif
