/**
 * @file microel.cpp
 * @author Luca Moretti
 * @version 0.1
 * @date 2026-12-12
 */
#include "microel.h"
#include "core/bus_HAL.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/settings.h"
#include "microel_logic.h"

static constexpr long MIN_CREDIT_CENTS = 200;
static constexpr long MAX_CREDIT_CENTS = 5000;

static void print_multiline(const String &text) {
    int line_start = 0;
    while (line_start < text.length()) {
        int line_end = text.indexOf('\n', line_start);
        if (line_end < 0) line_end = text.length();
        padprintln(text.substring(line_start, line_end));
        line_start = line_end + 1;
    }
}

Microel::~Microel() { releaseI2CBus(); }

void Microel::run() {
    drawMainBorderWithTitle("MICROEL");
    padprintln("");
    padprintln("Initializing I2C...");
    padprintln("Initializing PN532...");

    if (!nfc_.begin()) {
        displayError("PN532 not found!", true);
        return;
    }

    padprintln("PN532 ready for MIFARE.");
    delay(1000);
    set_state(State::IDLE_MODE);
    event_loop();
}

void Microel::event_loop() {
    while (!returnToMenu) {
        if (check(EscPress)) {
            returnToMenu = true;
            break;
        }

        if (check(SelPress)) select_state();
        if (returnToMenu) break;

        switch (current_state_) {
            case State::IDLE_MODE: show_main_menu(); break;
            case State::READ_TAG_MODE: read_tag(); break;
            case State::SET_CREDIT_MODE: change_credit(false); break;
            case State::ADD_CREDIT_MODE: change_credit(true); break;
            case State::CALCULATE_KEYS_MODE: calculate_keys_tag(); break;
        }
    }
}

void Microel::select_state() {
    options = {};
    options.emplace_back("Main Menu", [this]() { set_state(State::IDLE_MODE); });
    options.emplace_back("Read tag", [this]() { set_state(State::READ_TAG_MODE); });
    options.emplace_back("Set credit", [this]() { set_state(State::SET_CREDIT_MODE); });
    options.emplace_back("Add credit", [this]() { set_state(State::ADD_CREDIT_MODE); });
    options.emplace_back("Calculate Keys", [this]() { set_state(State::CALCULATE_KEYS_MODE); });
    loopOptions(options);
}

void Microel::set_state(State state) {
    current_state_ = state;
    screen_drawn_ = false;
    display_banner();
    delay(300);
}

void Microel::display_banner() {
    drawMainBorderWithTitle("MICROEL");

    switch (current_state_) {
        case State::READ_TAG_MODE: printSubtitle("READ TAG MODE"); break;
        case State::SET_CREDIT_MODE: printSubtitle("SET CREDIT MODE"); break;
        case State::ADD_CREDIT_MODE: printSubtitle("ADD CREDIT MODE"); break;
        case State::CALCULATE_KEYS_MODE: printSubtitle("CALCULATE KEYS MODE"); break;
        case State::IDLE_MODE: printSubtitle("MAIN MENU"); break;
    }

    tft.setTextSize(FP);
    padprintln("");
}

void Microel::show_main_menu() {
    if (screen_drawn_) {
        delay(50);
        return;
    }

    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.setTextSize(FP);
    padprintln("Microel version: 0.1");
    padprintln("");
    padprintln("Features:");
    padprintln("- Read Microel tag");
    padprintln("- Set credit on Microel tag");
    padprintln("- Add credit to Microel tag");
    padprintln("- Calculate Keys on Microel tag");
    padprintln("");

    tft.setTextColor(getColorVariation(bruceConfig.priColor), bruceConfig.bgColor);
    padprintln("Press [OK] to open menu");
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    screen_drawn_ = true;
}

bool Microel::prepare_tag() {
    display_banner();
    padprintln("Place a Microel tag on the reader.");
    padprintln("");

    if (microel_read_tag(microel_blocks, &nfc_)) return true;
    if (returnToMenu) return false;

    displayError("Microel tag read failed!");
    delay(2000);
    set_state(current_state_);
    return false;
}

void Microel::read_tag() {
    if (screen_drawn_) {
        delay(50);
        return;
    }

    if (!prepare_tag()) return;

    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    print_multiline(microel_get_info_string(microel_blocks));
    padprintln("");

    tft.setTextColor(getColorVariation(bruceConfig.priColor), bruceConfig.bgColor);
    padprintln("Press [OK] for Main Menu");
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    screen_drawn_ = true;
}

void Microel::change_credit(bool add) {
    if (screen_drawn_) {
        delay(50);
        return;
    }

    if (!prepare_tag()) return;

    const String prompt = add ? "Add cents (" : "Credit in cents (";
    String value = num_keyboard("", 5, prompt + microel_get_current_credit(microel_blocks) + "):");
    if (value == "\x1B") {
        set_state(current_state_);
        return;
    }

    const long entered_cents = value.toInt();
    const long current_cents = microel_blocks[0].credit;
    const long new_credit_cents = add ? current_cents + entered_cents : entered_cents;
    display_banner();
    padprintln("Updating Microel tag...");
    padprintln("");
    if (value.isEmpty() || entered_cents < MIN_CREDIT_CENTS || new_credit_cents > MAX_CREDIT_CENTS) {
        displayError("Invalid credit!", true);
        set_state(current_state_);
        return;
    }

    if (!microel_set_cents(microel_blocks, static_cast<uint16_t>(new_credit_cents))) {
        displayError("Impossible to update credit!", true);
        set_state(current_state_);
        return;
    }

    if (!microel_write_modified_blocks(microel_blocks, &nfc_)) {
        displayError("Tag write failed!", true);
        set_state(current_state_);
        return;
    }

    displaySuccess(add ? "Credit added successfully!" : "Credit set successfully!");
    delay(1000);
    set_state(State::IDLE_MODE);
}

void Microel::calculate_keys_tag() {
    if (screen_drawn_) {
        delay(50);
        return;
    }

    if (!prepare_tag()) return;

    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    print_multiline(microel_get_keys_string(microel_blocks));
    padprintln("");

    tft.setTextColor(getColorVariation(bruceConfig.priColor), bruceConfig.bgColor);
    padprintln("Press [OK] for Main Menu");
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    screen_drawn_ = true;
}

void startMicroel() {
    Microel microel;
    microel.run();
}
