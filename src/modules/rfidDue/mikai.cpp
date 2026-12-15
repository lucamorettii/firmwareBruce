/**
 * @file mikai.cpp
 * @author Luca Moretti
 * @version 0.1
 * @date 2026-12-12
 */
#include "mikai.h"
#include "core/bus_HAL.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/settings.h"
#include "mikai_logic.h"
#include <cstring>

static constexpr long MIN_CREDIT_CENTS = 5;
static constexpr long MAX_CREDIT_CENTS = 5000;

Mikai::~Mikai() {
    delete nfc_;
    releaseI2CBus();
}

void Mikai::run() {
    drawMainBorderWithTitle("MIKAI");
    padprintln("");
    padprintln("Initializing I2C...");

    // Init I2C
    TwoWire *Wire = acquireI2CBus();
    Wire->setClock(100000);

    padprintln("Initializing PN532...");

#if defined(PN532_IRQ) && defined(PN532_RF_REST)
    nfc_ = new Arduino_PN532_SRIX(PN532_IRQ, PN532_RF_REST);
    padprintln("Hardware mode (IRQ + RST)");
#else
    nfc_ = new Arduino_PN532_SRIX(-1, -1);
    padprintln("I2C-only mode");
#endif
    nfc_->setWire(Wire);

    if (!nfc_->init()) {
        displayError("PN532 not found!", true);
        return;
    }

    padprintln("Init OK, testing retries...");

    // Configure for SRIX
    if (!nfc_->setPassiveActivationRetries(0xFF)) {
        displayError("Retry config failed!", true);
        delay(500);
        return;
    }

    padprintln("Testing SRIX init...");
    if (!nfc_->SRIX_init()) {
        displayError("SRIX init failed!", true);
        return;
    }
    uint32_t ver = nfc_->getFirmwareVersion();
    if (ver) {
        uint8_t chip = (ver >> 24) & 0xFF;
        uint8_t fw_major = (ver >> 16) & 0xFF;
        uint8_t fw_minor = (ver >> 8) & 0xFF;

        padprintln("Chip: PN5" + String(chip, HEX));
        padprintln("FW: " + String(fw_major) + "." + String(fw_minor));
    }
    delay(1000);

    set_state(State::IDLE_MODE);
    event_loop();
}

void Mikai::event_loop() {
    while (1) {
        if (check(EscPress)) {
            returnToMenu = true;
            break;
        }

        if (check(SelPress)) select_state();
        if (returnToMenu) break;

        switch (current_state_) {
            case State::IDLE_MODE: show_main_menu(); break;
            case State::READ_TAG_MODE: read_tag(); break;
            case State::SET_CREDIT_MODE: set_credit_tag(); break;
            case State::ADD_CREDIT_MODE: add_credit_tag(); break;
            case State::RESET_MODE: reset_tag(); break;
            case State::IMPORT_VENDOR_MODE: import_vendor_tag(); break;
            case State::EXPORT_VENDOR_MODE: export_vendor_tag(); break;
        }
    }
}

void Mikai::select_state() {
    options = {};

    options.emplace_back("Main Menu", [this]() { set_state(State::IDLE_MODE); });
    options.emplace_back("Read tag", [this]() { set_state(State::READ_TAG_MODE); });
    options.emplace_back("Set credit", [this]() { set_state(State::SET_CREDIT_MODE); });
    options.emplace_back("Add credit", [this]() { set_state(State::ADD_CREDIT_MODE); });
    options.emplace_back("Reset tag", [this]() { set_state(State::RESET_MODE); });
    options.emplace_back("Import vendor tag", [this]() { set_state(State::IMPORT_VENDOR_MODE); });
    options.emplace_back("Export vendor tag", [this]() { set_state(State::EXPORT_VENDOR_MODE); });

    loopOptions(options);
}

void Mikai::set_state(State state) {
    current_state_ = state;
    screen_drawn_ = false;
    display_banner();
    delay(300);
}

void Mikai::display_banner() {
    drawMainBorderWithTitle("MIKAI");

    switch (current_state_) {
        case State::READ_TAG_MODE: printSubtitle("READ TAG MODE"); break;
        case State::SET_CREDIT_MODE: printSubtitle("SET CREDIT MODE"); break;
        case State::ADD_CREDIT_MODE: printSubtitle("ADD CREDIT MODE"); break;
        case State::RESET_MODE: printSubtitle("RESET MODE"); break;
        case State::IMPORT_VENDOR_MODE: printSubtitle("IMPORT VENDOR MODE"); break;
        case State::EXPORT_VENDOR_MODE: printSubtitle("EXPORT VENDOR MODE"); break;
        case State::IDLE_MODE: printSubtitle("MAIN MENU"); break;
    }

    tft.setTextSize(FP);
    padprintln("");
}

void Mikai::show_main_menu() {
    if (screen_drawn_) {
        delay(50);
        return;
    }

    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.setTextSize(FP);

    padprintln("Mikai version: 0.1");
    padprintln("");
    padprintln("Features:");
    padprintln("- Read Mikai tag");
    padprintln("- Set credit on Mikai tag");
    padprintln("- Add credit to Mikai tag");
    padprintln("- Reset Mikai tag");
    padprintln("- Import vendor data from Mikai tag");
    padprintln("- Export vendor data from Mikai tag");

    tft.setTextColor(getColorVariation(bruceConfig.priColor), bruceConfig.bgColor);
    padprintln("Press [OK] to open menu");
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);

    screen_drawn_ = true;
}

void Mikai::read_tag() {

    if (screen_drawn_) {
        delay(50);
        return;
    }

    display_banner();
    padprintln("Place a Mikai tag on the reader.");
    padprintln("");

    if (!mikai_read_tag(&srixKey, nfc_)) {
        if (returnToMenu) return;
        displayError("Mikai tag read failed!");
        delay(2000);
        set_state(State::READ_TAG_MODE);
        return;
    }

    memcpy(dump_, srixKey.srix4k->eeprom, sizeof(dump_));

    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);

    char info[1024];
    mikai_get_info_string(&srixKey, info, sizeof(info));
    for (char *line = strtok(info, "\n"); line != nullptr; line = strtok(nullptr, "\n")) {
        padprintln(String(line));
    }
    padprintln("");

    tft.setTextColor(getColorVariation(bruceConfig.priColor), bruceConfig.bgColor);
    padprintln("Press [OK] for Main Menu");
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);

    screen_drawn_ = true;
}

void Mikai::set_credit_tag() {

    if (screen_drawn_) {
        delay(50);
        return;
    }

    display_banner();
    padprintln("Place a Mikai tag on the reader.");
    padprintln("");

    if (!mikai_read_tag(&srixKey, nfc_)) {
        if (returnToMenu) return;
        displayError("Mikai tag read failed!");
        delay(2000);
        set_state(State::SET_CREDIT_MODE);
        return;
    }

    memcpy(dump_, srixKey.srix4k->eeprom, sizeof(dump_));

    uint8_t day = 15, month = 7, year = 26;
    uint16_t currentCredit = mikai_get_current_credit(&srixKey);
    String value = num_keyboard("", 5, "Credit in cents (" + String(currentCredit) + "):");
    if (value == "\x1B") { // User pressed ESC
        set_state(State::SET_CREDIT_MODE);
        return;
    }
    display_banner();
    padprintln("Updating Mikai tag...");
    padprintln("");
    long cents = value.toInt();
    if (value.isEmpty() || cents < MIN_CREDIT_CENTS || cents > MAX_CREDIT_CENTS) {
        displayError("Invalid credit!", true);
        set_state(State::SET_CREDIT_MODE);
        return;
    }

    int result = mikai_set_cents(&srixKey, (uint16_t)cents, day, month, year);
    if (result < 0 || !mikai_has_pending_writes(&srixKey)) {
        displayError("Impossible to set credit!", true);
        set_state(State::SET_CREDIT_MODE);
        return;
    }

    if (mikai_write_modified_blocks(&srixKey, nfc_) != 0) {
        if (returnToMenu) return;
        displayError("Tag write failed!", true);
        set_state(State::SET_CREDIT_MODE);
        return;
    }

    displaySuccess("Credit set successfully!");
    delay(1000);
    set_state(State::IDLE_MODE);
}

void Mikai::add_credit_tag() {

    if (screen_drawn_) {
        delay(50);
        return;
    }

    display_banner();
    padprintln("Place a Mikai tag on the reader.");
    padprintln("");

    if (!mikai_read_tag(&srixKey, nfc_)) {
        if (returnToMenu) return;
        displayError("Mikai tag read failed!");
        delay(2000);
        set_state(State::ADD_CREDIT_MODE);
        return;
    }

    memcpy(dump_, srixKey.srix4k->eeprom, sizeof(dump_));

    uint8_t day = 15, month = 7, year = 26;
    uint16_t currentCredit = mikai_get_current_credit(&srixKey);
    String value = num_keyboard("", 5, "Add cents (" + String(currentCredit) + "):");
    if (value == "\x1B") { // User pressed ESC
        set_state(State::ADD_CREDIT_MODE);
        return;
    }
    display_banner();
    padprintln("Updating Mikai tag...");
    padprintln("");
    long cents = value.toInt();
    if (value.isEmpty() || cents < MIN_CREDIT_CENTS || cents > MAX_CREDIT_CENTS) {
        displayError("Invalid credit!", true);
        set_state(State::ADD_CREDIT_MODE);
        return;
    }

    int result = mikai_add_cents(&srixKey, (uint16_t)cents, day, month, year);
    if (result < 0 || !mikai_has_pending_writes(&srixKey)) {
        displayError("Unable to add credit!", true);
        set_state(State::ADD_CREDIT_MODE);
        return;
    }

    if (mikai_write_modified_blocks(&srixKey, nfc_) != 0) {
        if (returnToMenu) return;
        displayError("Tag write failed!", true);
        set_state(State::ADD_CREDIT_MODE);
        return;
    }

    displaySuccess("Additional credit added!");
    delay(1000);
    set_state(State::IDLE_MODE);
}

void Mikai::reset_tag() {

    if (screen_drawn_) {
        delay(50);
        return;
    }

    display_banner();
    padprintln("Place a Mikai tag on the reader.");
    padprintln("");

    if (!mikai_read_tag(&srixKey, nfc_)) {
        displayError("Mikai tag read failed!");
        delay(2000);
        set_state(State::RESET_MODE);
        return;
    }

    memcpy(dump_, srixKey.srix4k->eeprom, sizeof(dump_));

    mikai_reset_key(&srixKey);
    if (!mikai_has_pending_writes(&srixKey)) {
        displayError("No changes to write!", true);
        set_state(State::RESET_MODE);
        return;
    }

    if (mikai_write_modified_blocks(&srixKey, nfc_) != 0) {
        displayError("Reset write failed!", true);
        set_state(State::RESET_MODE);
        return;
    }

    displaySuccess("Tag reset successfully!");
    delay(1000);
    set_state(State::IDLE_MODE);
}

void Mikai::import_vendor_tag() {
    if (screen_drawn_) {
        delay(50);
        return;
    }

    display_banner();
    padprintln("Select a vendor file from SD.");
    padprintln("");

    if (!setupSdCard()) {
        displayError("SD card not mounted!", true);
        delay(2000);
        set_state(State::IMPORT_VENDOR_MODE);
        return;
    }

    if (!SD.exists("/BruceRFID/Vendor")) {
        displayError("No vendor folder!", true);
        delay(2000);
        set_state(State::IMPORT_VENDOR_MODE);
        return;
    }

    File root = SD.open("/BruceRFID/Vendor");
    if (!root) {
        displayError("Failed to open vendor folder!", true);
        delay(2000);
        set_state(State::IMPORT_VENDOR_MODE);
        return;
    }

    String fileNames[64];
    int fileCount = 0;
    File file = root.openNextFile();
    while (file && fileCount < 64) {
        if (!file.isDirectory()) {
            String fname = String(file.name());
            if (fname.endsWith(".bin")) { fileNames[fileCount++] = fname; }
        }
        file = root.openNextFile();
    }
    root.close();

    if (fileCount == 0) {
        displayError("No .bin files found!", true);
        delay(2000);
        set_state(State::IMPORT_VENDOR_MODE);
        return;
    }

    options = {};
    for (int i = 0; i < fileCount; i++) {
        options.emplace_back(fileNames[i], []() {});
    }

    int chosen = loopOptions(options);
    if (chosen < 0) {
        set_state(State::IMPORT_VENDOR_MODE);
        return;
    }

    String selectedFile = fileNames[chosen];
    String filepath = "/BruceRFID/Vendor/" + selectedFile;

    File binFile = SD.open(filepath.c_str(), FILE_READ);
    if (!binFile) {
        displayError("Failed to open file!", true);
        delay(2000);
        set_state(State::IMPORT_VENDOR_MODE);
        return;
    }

    uint8_t vendorData[8];
    if (binFile.read(vendorData, sizeof(vendorData)) != sizeof(vendorData)) {
        binFile.close();
        displayError("Failed to read file!", true);
        delay(2000);
        set_state(State::IMPORT_VENDOR_MODE);
        return;
    }
    binFile.close();

    padprintln("Place a Mikai tag on the reader.");
    padprintln("");

    if (!mikai_read_tag(&srixKey, nfc_)) {
        if (returnToMenu) return;
        displayError("Mikai tag read failed!");
        delay(2000);
        set_state(State::IMPORT_VENDOR_MODE);
        return;
    }

    uint8_t block18[4], block19[4];
    memcpy(block18, vendorData, 4);
    memcpy(block19, vendorData + 4, 4);

    mikai_import_vendor(&srixKey, block18, block19);

    if (mikai_write_modified_blocks(&srixKey, nfc_) != 0) {
        if (returnToMenu) return;
        displayError("Tag write failed!", true);
        delay(2000);
        set_state(State::IMPORT_VENDOR_MODE);
        return;
    }

    displaySuccess("Vendor imported: " + filepath);
    delay(2000);
    set_state(State::IDLE_MODE);
}

void Mikai::export_vendor_tag() {
    if (screen_drawn_) {
        delay(50);
        return;
    }

    display_banner();
    padprintln("Place a Mikai tag on the reader.");
    padprintln("");

    if (!mikai_read_tag(&srixKey, nfc_)) {
        if (returnToMenu) return;
        displayError("Mikai tag read failed!");
        delay(2000);
        set_state(State::EXPORT_VENDOR_MODE);
        return;
    }

    uint8_t vendorData[8];
    int result = mikai_export_vendor(&srixKey, vendorData);
    if (result < 0) {
        displayError("No vendor data on tag!", true);
        delay(2000);
        set_state(State::EXPORT_VENDOR_MODE);
        return;
    }

    String name = keyboard("", 32, "Enter vendor name:");
    if (name == "\x1B") {
        set_state(State::EXPORT_VENDOR_MODE);
        return;
    }

    if (name.isEmpty()) {
        displayError("Name cannot be empty!", true);
        delay(2000);
        set_state(State::EXPORT_VENDOR_MODE);
        return;
    }

    if (!setupSdCard()) {
        displayError("SD card not mounted!", true);
        delay(2000);
        set_state(State::EXPORT_VENDOR_MODE);
        return;
    }

    if (!SD.exists("/BruceRFID") && !SD.mkdir("/BruceRFID")) {
        displayError("Failed to create folder!", true);
        delay(2000);
        set_state(State::EXPORT_VENDOR_MODE);
        return;
    }

    if (!SD.exists("/BruceRFID/Vendor") && !SD.mkdir("/BruceRFID/Vendor")) {
        displayError("Failed to create folder!", true);
        delay(2000);
        set_state(State::EXPORT_VENDOR_MODE);
        return;
    }

    String filepath = "/BruceRFID/Vendor/" + name + ".bin";
    File file = SD.open(filepath.c_str(), FILE_WRITE);
    if (!file) {
        displayError("Failed to create file!", true);
        delay(2000);
        set_state(State::EXPORT_VENDOR_MODE);
        return;
    }

    if (file.write(vendorData, sizeof(vendorData)) != sizeof(vendorData)) {
        file.close();
        displayError("Failed to write file!", true);
        delay(2000);
        set_state(State::EXPORT_VENDOR_MODE);
        return;
    }
    file.close();

    displaySuccess("Vendor exported: " + filepath);
    delay(2000);
    set_state(State::IDLE_MODE);
}

void startMikai() {
    Mikai mikai_tool;
    mikai_tool.run();
}
