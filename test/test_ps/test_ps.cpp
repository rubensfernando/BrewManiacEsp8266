#include <unity.h>
#include <Arduino.h>
#include <FS.h>
#include "ps.h"

extern FS& FileSystem;

void setUp(void) { FileSystem._reset(); }
void tearDown(void) {}

// --- EEPROM conversion macros ---

static void test_kP_roundtrip(void) {
    // kP is stored as a plain byte (offset by 100), so it only has 1-unit
    // resolution -- a fractional input like 37.5 truncates to 37 on the wire.
    byte encoded = kPtoEeprom(37.0);
    TEST_ASSERT_EQUAL(137, encoded);
    TEST_ASSERT_EQUAL_DOUBLE(37.0, kPfromEeprom(encoded));
}

static void test_kP_encode_truncates_fraction(void) {
    TEST_ASSERT_EQUAL(137, kPtoEeprom(37.5));
}

static void test_kI_roundtrip(void) {
    // kI is scaled by 250 because it's usually a small fraction
    byte encoded = kItoEeprom(0.2);
    TEST_ASSERT_EQUAL(150, encoded);
    TEST_ASSERT_EQUAL_DOUBLE(0.2, kIfromEeprom(encoded));
}

static void test_kD_roundtrip(void) {
    byte encoded = kDtoEeprom(10.0);
    TEST_ASSERT_EQUAL(110, encoded);
    TEST_ASSERT_EQUAL_DOUBLE(10.0, kDfromEeprom(encoded));
}

static void test_temp_roundtrip(void) {
    int16_t encoded = Temp2Eeprom(65.4);
    TEST_ASSERT_EQUAL(654, encoded);
    TEST_ASSERT_EQUAL_FLOAT(65.4, TempFromEeprom(encoded));
}

static void test_kP_default_is_100(void) {
    // documented default raw byte for kP/kI/kD is 200 -> 100.0 in real units
    TEST_ASSERT_EQUAL_DOUBLE(100.0, kPfromEeprom(200));
}

// --- EepromInit() seeds DEFAULT_EEPROM[] on first boot; verified through the
// public readSetting() API (DEFAULT_EEPROM itself has internal linkage in
// ps.cpp, so this also exercises the real load path end-to-end). ---

static void test_eepromInit_seeds_defaults_on_first_boot(void) {
    EepromInit();
    TEST_ASSERT_EQUAL(200, readSetting(PS_kP));
    TEST_ASSERT_EQUAL(200, readSetting(PS_kI));
    TEST_ASSERT_EQUAL(200, readSetting(PS_kD));
    TEST_ASSERT_EQUAL(99, readSetting(PS_BoilTemp));
    TEST_ASSERT_EQUAL(85, readSetting(PS_BoilHeat));
}

static void test_eepromInit_preserves_existing_valid_data(void) {
    EepromInit();
    updateSetting(PS_BoilTemp, 77);
    commitSetting();

    EepromInit(); // simulate reboot; magic marker is intact -> must NOT reseed
    TEST_ASSERT_EQUAL(77, readSetting(PS_BoilTemp));
}

static void test_updateSetting_returns_false_when_unchanged(void) {
    EepromInit();
    updateSetting(PS_BoilTemp, 50);
    TEST_ASSERT_FALSE(updateSetting(PS_BoilTemp, 50));
    TEST_ASSERT_TRUE(updateSetting(PS_BoilTemp, 51));
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_kP_roundtrip);
    RUN_TEST(test_kP_encode_truncates_fraction);
    RUN_TEST(test_kI_roundtrip);
    RUN_TEST(test_kD_roundtrip);
    RUN_TEST(test_temp_roundtrip);
    RUN_TEST(test_kP_default_is_100);
    RUN_TEST(test_eepromInit_seeds_defaults_on_first_boot);
    RUN_TEST(test_eepromInit_preserves_existing_valid_data);
    RUN_TEST(test_updateSetting_returns_false_when_unchanged);
    return UNITY_END();
}
