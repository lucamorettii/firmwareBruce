/**
 * @file YBB.cpp
 * @author Luca Moretti
 * @version 0.1
 * @date 2026-12-12
 */
#include "YBB.h"
#include "core/bus_HAL.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include "core/settings.h"

static constexpr uint8_t CREDIT_BLOCK = 6;
static constexpr uint32_t TAG_READ_TIMEOUT_MS = 5000;
static constexpr long MIN_CREDIT_CENTS = 10;
static constexpr long MAX_CREDIT_CENTS = 2000;
static constexpr char KEYS_PATH[] = "/BruceRFID/YBB.keys";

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

YBB::~YBB() { releaseI2CBus(); }

void YBB::run() {
    drawMainBorderWithTitle("YBB");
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

void YBB::event_loop() {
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

void YBB::select_state() {
    options = {};
    options.emplace_back("Main Menu", [this]() { set_state(State::IDLE_MODE); });
    options.emplace_back("Read tag", [this]() { set_state(State::READ_TAG_MODE); });
    options.emplace_back("Set credit", [this]() { set_state(State::SET_CREDIT_MODE); });
    options.emplace_back("Add credit", [this]() { set_state(State::ADD_CREDIT_MODE); });
    loopOptions(options);
}

void YBB::set_state(State state) {
    current_state_ = state;
    screen_drawn_ = false;
    display_banner();
    delay(300);
}

void YBB::display_banner() {
    drawMainBorderWithTitle("YBB");

    switch (current_state_) {
        case State::READ_TAG_MODE: printSubtitle("READ TAG MODE"); break;
        case State::SET_CREDIT_MODE: printSubtitle("SET CREDIT MODE"); break;
        case State::ADD_CREDIT_MODE: printSubtitle("ADD CREDIT MODE"); break;
        case State::IDLE_MODE: printSubtitle("MAIN MENU"); break;
    }

    tft.setTextSize(FP);
    padprintln("");
}

void YBB::show_main_menu() {
    if (screen_drawn_) {
        delay(50);
        return;
    }

    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.setTextSize(FP);
    padprintln("YBB version: 0.1");
    padprintln("");
    padprintln("Features:");
    padprintln("- Read YBB tag");
    padprintln("- Set credit on YBB tag");
    padprintln("- Add credit to YBB tag");
    padprintln("");

    tft.setTextColor(getColorVariation(bruceConfig.priColor), bruceConfig.bgColor);
    padprintln("Press [OK] to open menu");
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    screen_drawn_ = true;
}

bool YBB::load_ybb_keys() {
    bruceConfig.ensureMifareKeysLoaded();

    if (!setupSdCard()) {
        displayError("SD card not available!", true);
        return false;
    }
    if (!SD.exists(KEYS_PATH)) {
        displayError("File YBB.keys not found", true);
        return false;
    }

    File keys_file = SD.open(KEYS_PATH);
    if (!keys_file) {
        displayError("Failed to open YBB.keys", true);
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

bool YBB::read_credit_block(uint8_t *buffer) {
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

bool YBB::prepare_credit_block(uint8_t *buffer) {
    display_banner();
    padprintln("Place a YBB tag on the reader.");
    padprintln("");

    if (!load_ybb_keys()) {
        if (!returnToMenu) set_state(State::IDLE_MODE);
        return false;
    }

    if (read_credit_block(buffer)) return true;
    if (returnToMenu) return false;

    displayError("YBB tag read failed!");
    delay(2000);
    set_state(current_state_);
    return false;
}

void YBB::read_tag() {
    if (screen_drawn_) {
        delay(50);
        return;
    }

    uint8_t buffer[18];
    if (!prepare_credit_block(buffer)) return;

    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    padprintln("UID: " + nfc_.printableUID.uid);
    padprintln("Type: " + nfc_.printableUID.picc_type);
    padprintln("Credit: " + format_credit_euro(credit_cents_from_block(buffer)));
    padprintln("");

    tft.setTextColor(getColorVariation(bruceConfig.priColor), bruceConfig.bgColor);
    padprintln("Press [OK] for Main Menu");
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    screen_drawn_ = true;
}

void YBB::change_credit(bool add) {
    if (screen_drawn_) {
        delay(50);
        return;
    }

    uint8_t buffer[18];
    if (!prepare_credit_block(buffer)) return;

    const uint16_t current_credit_cents = credit_cents_from_block(buffer);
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

    write_credit_block(buffer, static_cast<uint16_t>(new_credit_cents));
}

void YBB::write_credit_block(uint8_t *buffer, uint16_t credit_cents) {
    buffer[1] = static_cast<uint8_t>(credit_cents >> 8);
    buffer[2] = static_cast<uint8_t>(credit_cents);

    display_banner();
    padprintln("Updating YBB tag...");
    padprintln("");
    if (nfc_.writeMifareBlock(CREDIT_BLOCK, buffer) != 0) {
        displayError("YBB tag write failed!", true);
        set_state(current_state_);
        return;
    }

    displaySuccess(
        current_state_ == State::SET_CREDIT_MODE ? "Credit set successfully!" : "Credit added successfully!"
    );
    delay(1000);
    set_state(State::IDLE_MODE);
}

void startYBB() {
    YBB ybb;
    ybb.run();
}
