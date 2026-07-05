#include <unity.h>
#include <Arduino.h>
#include <FS.h>
#include "automation.h"

extern FS& FileSystem;

// CAutomation::formatJson is protected; exposing it here lets the test drive
// serialization directly against in-memory buffers, without needing a file on
// disk, per the plan's "pure logic" testing track.
class TestableAutomation : public CAutomation {
public:
    using CAutomation::formatJson;
};

void setUp(void) { FileSystem._reset(); }
void tearDown(void) {}

static void test_formatJson_roundtrip_via_load(void) {
    TestableAutomation a;
    a.setBoilTime(75);
    for (uint8_t i = 0; i < MAXIMUM_STAGE_NUMBER; i++) {
        a.setStageTime(i, 10 + i);
        a.setStageTemperature(i, 60.0f + i);
    }
    a.setNumberOfHops(2);
    a.setTimeOfHop(0, 60);
    a.setTimeOfHop(1, 15);

    char buffer[512];
    size_t len = a.formatJson(buffer, sizeof(buffer));
    buffer[len] = '\0';

    FileSystem._setFileContent(AUTOMATION_FILE, buffer);

    CAutomation reloaded;
    TEST_ASSERT_TRUE(reloaded.load());
    TEST_ASSERT_EQUAL(75, reloaded.boilTime());
    TEST_ASSERT_EQUAL(2, reloaded.numberOfHops());
    TEST_ASSERT_EQUAL(60, reloaded.timeOfHop(0));
    TEST_ASSERT_EQUAL(15, reloaded.timeOfHop(1));
    for (uint8_t i = 2; i < MAXIMUM_STAGE_NUMBER; i++) {
        // stageTime(0) is forced to 1 by load(); stageTime(1) passes through
        // untouched, so only compare stages from index 2 onward here.
        TEST_ASSERT_EQUAL(10 + i, reloaded.stageTime(i));
        TEST_ASSERT_EQUAL_FLOAT(60.0f + i, reloaded.stageTemperature(i));
    }
}

static void test_load_forces_first_stage_time_to_one(void) {
    TestableAutomation a;
    a.setStageTime(0, 99);
    char buffer[512];
    size_t len = a.formatJson(buffer, sizeof(buffer));
    buffer[len] = '\0';
    FileSystem._setFileContent(AUTOMATION_FILE, buffer);

    CAutomation reloaded;
    reloaded.load();
    TEST_ASSERT_EQUAL(1, reloaded.stageTime(0));
}

static void test_load_uses_default_recipe_when_no_file_exists(void) {
    CAutomation a;
    TEST_ASSERT_TRUE(a.load());
    TEST_ASSERT_EQUAL(60, a.boilTime());
    TEST_ASSERT_EQUAL(1, a.numberOfHops());
    TEST_ASSERT_EQUAL(60, a.timeOfHop(0));
    // rest_tp default: [55,65,0,0,0,0,0,76]
    TEST_ASSERT_EQUAL_FLOAT(55, a.stageTemperature(0));
    TEST_ASSERT_EQUAL_FLOAT(65, a.stageTemperature(1));
    TEST_ASSERT_EQUAL_FLOAT(76, a.stageTemperature(7));
    // the default file must now exist for next boot
    TEST_ASSERT_TRUE(FileSystem.exists(AUTOMATION_FILE));
}

static void test_hopstand_session_roundtrip(void) {
    TestableAutomation a;
    a.setBoilTime(60);
    a.setNumberOfHops(1);
    a.setTimeOfHop(0, 60);
    a.setNumberOfHopStandSession(1);
    a.setSessionStartTemperature(0, 80.0f);
    a.setSessionKeepTemperature(0, 75.0f);
    a.setNumberOfHopInSession(0, 2);
    a.setHopInSession(0, 0, 5);
    a.setHopInSession(0, 1, 10);

    char buffer[512];
    size_t len = a.formatJson(buffer, sizeof(buffer));
    buffer[len] = '\0';
    FileSystem._setFileContent(AUTOMATION_FILE, buffer);

    CAutomation reloaded;
    TEST_ASSERT_TRUE(reloaded.load());
    // reloaded via CAutomation's public API isn't exposed for hop-stand
    // fields directly through automation.h getters beyond hopInSession/etc,
    // which are public, so we can assert on those:
    TEST_ASSERT_EQUAL(2, reloaded.numberOfHopInSession(0));
    TEST_ASSERT_EQUAL(5, reloaded.hopInSession(0, 0));
    TEST_ASSERT_EQUAL(10, reloaded.hopInSession(0, 1));
}

static void test_postBoilHopIndex_first_session(void) {
    CAutomation a;
    a.setNumberOfHopStandSession(0);
    TEST_ASSERT_EQUAL(1, a.postBoilHopIndex(0, 0));
    TEST_ASSERT_EQUAL(2, a.postBoilHopIndex(0, 1));
}

static void test_postBoilHopIndex_accounts_for_earlier_sessions(void) {
    TestableAutomation a;
    a.setNumberOfHopStandSession(2);
    a.setNumberOfHopInSession(0, 3);
    a.setNumberOfHopInSession(1, 2);
    // index for hop 0 of session 2 must skip past all hops of sessions 0 and 1
    TEST_ASSERT_EQUAL(3 + 2 + 1, a.postBoilHopIndex(2, 0));
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_formatJson_roundtrip_via_load);
    RUN_TEST(test_load_forces_first_stage_time_to_one);
    RUN_TEST(test_load_uses_default_recipe_when_no_file_exists);
    RUN_TEST(test_hopstand_session_roundtrip);
    RUN_TEST(test_postBoilHopIndex_first_session);
    RUN_TEST(test_postBoilHopIndex_accounts_for_earlier_sessions);
    return UNITY_END();
}
