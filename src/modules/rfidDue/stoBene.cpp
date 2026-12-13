/**
 * @file stoBene.cpp
 * @author Luca Moretti
 * @version 0.1
 * @date 2026-12-12
 */
#include "stoBene.h"
#include "core/bus_HAL.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include "core/settings.h"

static constexpr uint8_t CREDIT_BLOCK = 54;
static constexpr uint8_t PREVIOUS_CREDIT_BLOCK = 50;
static constexpr uint32_t TAG_READ_TIMEOUT_MS = 5000;
static constexpr long MIN_CREDIT_CENTS = 10;
static constexpr long MAX_CREDIT_CENTS = 2000;
static constexpr char KEYS_PATH[] = "/BruceRFID/StoBene.keys";

static String format_credit_euro(uint16_t credit_cents) {
    const uint16_t euros = credit_cents / 100;
    const uint16_t cents = credit_cents % 100;
    String result = String(euros) + ".";
    if (cents < 10) result += "0";
    result += String(cents) + " euro";
    return result;
}

static uint16_t credit_cents_from_block(const uint8_t *buffer) {
    return (static_cast<uint16_t>(buffer[1]) << 8) | static_cast<uint16_t>(buffer[2]);
}

StoBene::~StoBene() { releaseI2CBus(); }

void StoBene::run() {
    drawMainBorderWithTitle("Sto&Bene");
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

void StoBene::event_loop() {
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

void StoBene::select_state() {
    options = {};
    options.emplace_back("Main Menu", [this]() { set_state(State::IDLE_MODE); });
    options.emplace_back("Read tag", [this]() { set_state(State::READ_TAG_MODE); });
    options.emplace_back("Set credit", [this]() { set_state(State::SET_CREDIT_MODE); });
    options.emplace_back("Add credit", [this]() { set_state(State::ADD_CREDIT_MODE); });
    loopOptions(options);
}

void StoBene::set_state(State state) {
    current_state_ = state;
    screen_drawn_ = false;
    display_banner();
    delay(300);
}

void StoBene::display_banner() {
    drawMainBorderWithTitle("Sto&Bene");

    switch (current_state_) {
        case State::READ_TAG_MODE: printSubtitle("READ TAG MODE"); break;
        case State::SET_CREDIT_MODE: printSubtitle("SET CREDIT MODE"); break;
        case State::ADD_CREDIT_MODE: printSubtitle("ADD CREDIT MODE"); break;
        case State::IDLE_MODE: printSubtitle("MAIN MENU"); break;
    }

    tft.setTextSize(FP);
    padprintln("");
}

void StoBene::show_main_menu() {
    if (screen_drawn_) {
        delay(50);
        return;
    }

    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.setTextSize(FP);
    padprintln("Sto&Bene version: 0.1");
    padprintln("");
    padprintln("Features:");
    padprintln("- Read Sto&Bene tag");
    padprintln("- Set credit on Sto&Bene tag");
    padprintln("- Add credit to Sto&Bene tag");
    padprintln("");

    tft.setTextColor(getColorVariation(bruceConfig.priColor), bruceConfig.bgColor);
    padprintln("Press [OK] to open menu");
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    screen_drawn_ = true;
}

bool StoBene::load_stobene_keys() {
    bruceConfig.ensureMifareKeysLoaded();

    if (!setupSdCard()) {
        displayError("SD card not available!", true);
        return false;
    }
    if (!SD.exists(KEYS_PATH)) {
        displayError("File StoBene.keys not found", true);
        return false;
    }

    File keys_file = SD.open(KEYS_PATH);
    if (!keys_file) {
        displayError("Failed to open StoBene.keys", true);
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

bool StoBene::read_credit_blocks(uint8_t *credit_buffer, uint8_t *previous_buffer) {
    const uint32_t start = millis();
    bool credit_read = false;
    while (millis() - start < TAG_READ_TIMEOUT_MS) {
        if (check(EscPress)) {
            returnToMenu = true;
            return false;
        }
        if (nfc_.readMifareBlock(CREDIT_BLOCK, credit_buffer) == 0) {
            credit_read = true;
            break;
        }
        delay(10);
    }
    if (!credit_read) return false;

    const uint32_t previous_start = millis();
    while (millis() - previous_start < TAG_READ_TIMEOUT_MS) {
        if (check(EscPress)) {
            returnToMenu = true;
            return false;
        }
        if (nfc_.readMifareBlock(PREVIOUS_CREDIT_BLOCK, previous_buffer) == 0) return true;
        delay(10);
    }
    return false;
}

bool StoBene::prepare_credit_blocks(uint8_t *credit_buffer, uint8_t *previous_buffer) {
    display_banner();
    padprintln("Place a Sto&Bene tag on the reader.");
    padprintln("");

    if (!load_stobene_keys()) {
        if (!returnToMenu) set_state(State::IDLE_MODE);
        return false;
    }

    if (read_credit_blocks(credit_buffer, previous_buffer)) return true;
    if (returnToMenu) return false;

    displayError("Sto&Bene tag read failed!");
    delay(2000);
    set_state(current_state_);
    return false;
}

void StoBene::read_tag() {
    if (screen_drawn_) {
        delay(50);
        return;
    }

    uint8_t credit_buffer[18];
    uint8_t previous_buffer[18];
    if (!prepare_credit_blocks(credit_buffer, previous_buffer)) return;

    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    padprintln("UID: " + nfc_.printableUID.uid);
    padprintln("Type: " + nfc_.printableUID.picc_type);
    padprintln("Credit: " + format_credit_euro(credit_cents_from_block(credit_buffer)));
    padprintln("Previous credit: " + format_credit_euro(credit_cents_from_block(previous_buffer)));
    padprintln("");

    tft.setTextColor(getColorVariation(bruceConfig.priColor), bruceConfig.bgColor);
    padprintln("Press [OK] for Main Menu");
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    screen_drawn_ = true;
}

void StoBene::change_credit(bool add) {
    if (screen_drawn_) {
        delay(50);
        return;
    }

    uint8_t credit_buffer[18];
    uint8_t previous_buffer[18];
    if (!prepare_credit_blocks(credit_buffer, previous_buffer)) return;

    const uint16_t current_credit_cents = credit_cents_from_block(credit_buffer);
    const String prompt = add ? "Add cents (" : "Credit in cents (";
    String value = num_keyboard("", 5, prompt + String(current_credit_cents) + "):");
    if (value == "\x1B") {
        set_state(current_state_);
        return;
    }

    const long entered_cents = value.toInt();
    const long new_credit_cents =
        add ? static_cast<long>(current_credit_cents) + entered_cents : entered_cents;
    if (value.isEmpty() || entered_cents < MIN_CREDIT_CENTS || new_credit_cents < MIN_CREDIT_CENTS ||
        new_credit_cents > MAX_CREDIT_CENTS) {
        displayError("Invalid credit!", true);
        set_state(current_state_);
        return;
    }

    write_credit_blocks(credit_buffer, previous_buffer, static_cast<uint16_t>(new_credit_cents));
}

void StoBene::write_credit_blocks(uint8_t *credit_buffer, uint8_t *previous_buffer, uint16_t credit_cents) {
    const uint16_t previous_credit_cents = static_cast<uint16_t>(static_cast<int32_t>(credit_cents) - 100);
    credit_buffer[1] = static_cast<uint8_t>(credit_cents >> 8);
    credit_buffer[2] = static_cast<uint8_t>(credit_cents);
    previous_buffer[1] = static_cast<uint8_t>(previous_credit_cents >> 8);
    previous_buffer[2] = static_cast<uint8_t>(previous_credit_cents);

    display_banner();
    padprintln("Updating Sto&Bene tag...");
    padprintln("");
    if (nfc_.writeMifareBlock(PREVIOUS_CREDIT_BLOCK, previous_buffer) != 0 ||
        nfc_.writeMifareBlock(CREDIT_BLOCK, credit_buffer) != 0) {
        displayError("Sto&Bene tag write failed!", true);
        set_state(current_state_);
        return;
    }

    displaySuccess(
        current_state_ == State::SET_CREDIT_MODE ? "Credit set successfully!" : "Credit added successfully!"
    );
    delay(1000);
    set_state(State::IDLE_MODE);
}

void startStoBene() {
    StoBene stoBene;
    stoBene.run();
}
