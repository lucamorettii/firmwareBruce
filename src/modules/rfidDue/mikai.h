/**
 * @file mikai.h
 * @author Luca Moretti
 * @version 0.1
 * @date 2026-12-12
 */
#ifndef BRUCE_MIKAI_H
#define BRUCE_MIKAI_H

#include "pn532_srix.h"
#include <Arduino.h>

class Mikai {
public:
    Mikai() = default;
    ~Mikai();

    Mikai(const Mikai &) = delete;
    Mikai &operator=(const Mikai &) = delete;

    void run();

private:
    enum class State {
        IDLE_MODE,
        READ_TAG_MODE,
        SET_CREDIT_MODE,
        ADD_CREDIT_MODE,
        RESET_MODE,
        IMPORT_VENDOR_MODE,
        EXPORT_VENDOR_MODE
    };

    Arduino_PN532_SRIX *nfc_ = nullptr;
    State current_state_ = State::IDLE_MODE;
    bool screen_drawn_ = false;

    // RAM storage for 128 blocks (512 bytes)
    uint8_t dump_[128 * 4];

    void event_loop();
    void display_banner();
    void select_state();
    void set_state(State state);
    void read_tag();
    void set_credit_tag();
    void add_credit_tag();
    void reset_tag();
    void import_vendor_tag();
    void export_vendor_tag();
    void show_main_menu();
};

void startMikai();

#endif
