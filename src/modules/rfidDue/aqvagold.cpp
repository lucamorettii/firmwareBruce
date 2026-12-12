/**
 * @file aqvagold.cpp
 * @author Luca Moretti
 * @version 0.1
 * @date 2026-12-12
 */
#include "aqvagold.h"
#include "core/bus_HAL.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include "core/settings.h"

static constexpr uint8_t CREDIT_BLOCK = 12;
static constexpr uint32_t TAG_READ_TIMEOUT_MS = 5000;
static constexpr long UNITS_PER_CENT = 10;
static constexpr long MIN_CREDIT_CENTS = 5;
static constexpr long MIN_CREDIT_UNITS = MIN_CREDIT_CENTS * UNITS_PER_CENT;
static constexpr long MAX_CREDIT_UNITS = 10000;
static constexpr char KEYS_PATH[] = "/BruceRFID/Aqvagold.keys";

static String format_credit_euro(uint16_t credit_units) {
    const uint16_t euros = credit_units / 1000;
    const uint16_t fractional_units = credit_units % 1000;
    String result = String(euros) + ".";
    if (fractional_units < 100) result += "0";
    if (fractional_units < 10) result += "0";
    result += String(fractional_units) + " euro";
    return result;
}

static uint16_t credit_units_from_block(const uint8_t *buffer) {
    return static_cast<uint16_t>(buffer[0]) | (static_cast<uint16_t>(buffer[1]) << 8);
}

Aqvagold::~Aqvagold() { releaseI2CBus(); }

void Aqvagold::run() {
    drawMainBorderWithTitle("AQVAGOLD");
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

void Aqvagold::event_loop() {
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
        }
    }
}

void Aqvagold::select_state() {
    options = {};
    options.emplace_back("Main Menu", [this]() { set_state(State::IDLE_MODE); });
    options.emplace_back("Read tag", [this]() { set_state(State::READ_TAG_MODE); });
    options.emplace_back("Set credit", [this]() { set_state(State::SET_CREDIT_MODE); });
    options.emplace_back("Add credit", [this]() { set_state(State::ADD_CREDIT_MODE); });
    loopOptions(options);
}

void Aqvagold::set_state(State state) {
    current_state_ = state;
    screen_drawn_ = false;
    display_banner();
    delay(300);
}

void Aqvagold::display_banner() {
    drawMainBorderWithTitle("AQVAGOLD");

    switch (current_state_) {
        case State::READ_TAG_MODE: printSubtitle("READ TAG MODE"); break;
        case State::SET_CREDIT_MODE: printSubtitle("SET CREDIT MODE"); break;
        case State::ADD_CREDIT_MODE: printSubtitle("ADD CREDIT MODE"); break;
        case State::IDLE_MODE: printSubtitle("MAIN MENU"); break;
    }

    tft.setTextSize(FP);
    padprintln("");
}

void Aqvagold::show_main_menu() {
    if (screen_drawn_) {
        delay(50);
        return;
    }

    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.setTextSize(FP);
    padprintln("AQVAGOLD version: 0.1");
    padprintln("");
    padprintln("Features:");
    padprintln("- Read Aqvagold tag");
    padprintln("- Set credit on Aqvagold tag");
    padprintln("- Add credit to Aqvagold tag");
    padprintln("");

    tft.setTextColor(getColorVariation(bruceConfig.priColor), bruceConfig.bgColor);
    padprintln("Press [OK] to open menu");
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    screen_drawn_ = true;
}

bool Aqvagold::load_aqvagold_keys() {
    bruceConfig.ensureMifareKeysLoaded();

    if (!setupSdCard()) {
        displayError("SD card not available!", true);
        return false;
    }
    if (!SD.exists(KEYS_PATH)) {
        displayError("File Aqvagold.keys not found", true);
        return false;
    }

    File keys_file = SD.open(KEYS_PATH);
    if (!keys_file) {
        displayError("Failed to open Aqvagold.keys", true);
        return false;
    }

    while (keys_file.available()) {
        if (check(EscPress)) {
            returnToMenu = true;
            keys_file.close();
            return false;
        }

        String key_line = keys_file.readStringUntil('\n');
        key_line.trim();
        key_line.toUpperCase();
        if (key_line.length() == 12) bruceConfig.mifareKeys.insert(key_line);
    }
    keys_file.close();
    return true;
}

bool Aqvagold::read_credit_block(uint8_t *buffer) {
    const uint32_t start = millis();
    while (millis() - start < TAG_READ_TIMEOUT_MS) {
        if (check(EscPress)) {
            returnToMenu = true;
            return false;
        }
        if (nfc_.readMifareBlock(CREDIT_BLOCK, buffer) == 0) return true;
        delay(10);
    }
    return false;
}

bool Aqvagold::prepare_credit_block(uint8_t *buffer) {
    display_banner();
    padprintln("Place an Aqvagold tag on the reader.");
    padprintln("");

    if (!load_aqvagold_keys()) {
        if (!returnToMenu) set_state(State::IDLE_MODE);
        return false;
    }

    if (read_credit_block(buffer)) return true;
    if (returnToMenu) return false;

    displayError("Aqvagold tag read failed!");
    delay(2000);
    set_state(current_state_);
    return false;
}

void Aqvagold::read_tag() {
    if (screen_drawn_) {
        delay(50);
        return;
    }

    uint8_t buffer[18];
    if (!prepare_credit_block(buffer)) return;

    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    padprintln("UID: " + nfc_.printableUID.uid);
    padprintln("Type: " + nfc_.printableUID.picc_type);
    padprintln("Credit: " + format_credit_euro(credit_units_from_block(buffer)));
    padprintln("");

    tft.setTextColor(getColorVariation(bruceConfig.priColor), bruceConfig.bgColor);
    padprintln("Press [OK] for Main Menu");
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    screen_drawn_ = true;
}

void Aqvagold::change_credit(bool add) {
    if (screen_drawn_) {
        delay(50);
        return;
    }

    uint8_t buffer[18];
    if (!prepare_credit_block(buffer)) return;

    const uint16_t current_credit_units = credit_units_from_block(buffer);
    const String prompt = add ? "Add cents (" : "Credit in cents (";
    String value = num_keyboard("", 5, prompt + format_credit_euro(current_credit_units) + "):");
    if (value == "\x1B") {
        set_state(current_state_);
        return;
    }

    const long entered_cents = value.toInt();
    const long new_credit_units =
        add ? current_credit_units + entered_cents * UNITS_PER_CENT : entered_cents * UNITS_PER_CENT;
    if (value.isEmpty() || entered_cents < MIN_CREDIT_CENTS || new_credit_units < MIN_CREDIT_UNITS ||
        new_credit_units > MAX_CREDIT_UNITS) {
        displayError("Invalid credit!", true);
        set_state(current_state_);
        return;
    }

    write_credit_block(buffer, static_cast<uint16_t>(new_credit_units));
}

void Aqvagold::write_credit_block(uint8_t *buffer, uint16_t credit_units) {
    buffer[0] = static_cast<uint8_t>(credit_units);
    buffer[1] = static_cast<uint8_t>(credit_units >> 8);

    const uint32_t complement = ~static_cast<uint32_t>(credit_units);
    for (uint8_t i = 0; i < 4; ++i) { buffer[4 + i] = static_cast<uint8_t>(complement >> (8 * i)); }
    buffer[8] = buffer[0];
    buffer[9] = buffer[1];

    display_banner();
    padprintln("Updating Aqvagold tag...");
    padprintln("");
    if (nfc_.writeMifareBlock(CREDIT_BLOCK, buffer) != 0) {
        displayError("Aqvagold tag write failed!", true);
        set_state(current_state_);
        return;
    }

    displaySuccess(
        current_state_ == State::SET_CREDIT_MODE ? "Credit set successfully!" : "Credit added successfully!"
    );
    delay(1000);
    set_state(State::IDLE_MODE);
}

void startAqvagold() {
    Aqvagold aqvagold;
    aqvagold.run();
}
