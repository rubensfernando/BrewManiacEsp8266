#include <unity.h>
#include <Arduino.h>
#include <FS.h>
#include <vector>
#define DBG_PRINTF(...)
#include "config.h"
#include "BrewLogger.h"

extern FS& FileSystem;

// processSavedData/initProcessingResume/endProcessingResume operate purely on
// an in-memory buffer (no FS access) -- exposing them via a test subclass lets
// us feed synthetic binary log records directly, per the plan's testing
// strategy for BrewLogger.h.
class TestableBrewLogger : public BrewLogger {
public:
    using BrewLogger::initProcessingResume;
    using BrewLogger::endProcessingResume;
    using BrewLogger::processSavedData;
    using BrewLogger::_time;
    using BrewLogger::_stage;
    using BrewLogger::_sensorNumber;
    using BrewLogger::_tempLogPeriod;
    using BrewLogger::_starttime;
};

void setUp(void) { FileSystem._reset(); }
void tearDown(void) {}

static void appendStartLog(std::vector<uint8_t>& buf, uint8_t sensors, uint16_t periodSeconds, uint32_t startTime) {
    buf.push_back(StartLogTag);
    buf.push_back(sensors | 0xE0); // Celsius
    buf.push_back((periodSeconds >> 8) & 0xFF);
    buf.push_back(periodSeconds & 0xFF);
    buf.push_back((startTime >> 24) & 0xFF);
    buf.push_back((startTime >> 16) & 0xFF);
    buf.push_back((startTime >> 8) & 0xFF);
    buf.push_back(startTime & 0xFF);
}

static void appendStage(std::vector<uint8_t>& buf, uint8_t stage) {
    buf.push_back(StageTag);
    buf.push_back(stage);
}

static void appendEvent(std::vector<uint8_t>& buf, uint8_t event) {
    buf.push_back(EventTag);
    buf.push_back(event);
}

static void appendTemperature(std::vector<uint8_t>& buf) {
    // any 2-byte record with the top bit of the first byte clear counts as a
    // temperature sample in processSavedData's tick counter.
    buf.push_back(0x01);
    buf.push_back(0x2C);
}

// --- StartLogTag header parsing ---

static void test_processSavedData_parses_start_log_header(void) {
    TestableBrewLogger logger;
    logger.initProcessingResume();

    std::vector<uint8_t> buf;
    appendStartLog(buf, 2, 60, 1700000000UL);

    logger.processSavedData((char*)buf.data(), buf.size());

    TEST_ASSERT_EQUAL(2, logger._sensorNumber);
    TEST_ASSERT_EQUAL(60000, logger._tempLogPeriod); // stored as milliseconds
    TEST_ASSERT_EQUAL_UINT32(1700000000UL, logger._starttime);
}

// --- timer never started -> INVALID_RECOVERY_TIME sentinel ---

static void test_endProcessingResume_reports_invalid_when_never_started(void) {
    TestableBrewLogger logger;
    logger.initProcessingResume();

    std::vector<uint8_t> buf;
    appendStartLog(buf, 1, 60, 0);
    appendTemperature(buf);
    appendTemperature(buf);
    logger.processSavedData((char*)buf.data(), buf.size());
    logger.endProcessingResume();

    TEST_ASSERT_EQUAL_UINT32((uint32_t)INVALID_RECOVERY_TIME, logger._time);
}

// --- RemoteEventTemperatureReached(1) starts the timer; elapsed samples become minutes ---

static void test_processSavedData_computes_elapsed_time_from_temp_event(void) {
    TestableBrewLogger logger;
    logger.initProcessingResume();

    std::vector<uint8_t> buf;
    appendStartLog(buf, 1, 60, 0); // 60s period -> 1 sample per minute
    appendEvent(buf, 1); // RemoteEventTemperatureReached: starts the timer
    for (int i = 0; i < 5; i++) appendTemperature(buf);

    logger.processSavedData((char*)buf.data(), buf.size());
    logger.endProcessingResume();

    // 5 temperature ticks / 1 sensor = 5 ticks elapsed since the timer started
    TEST_ASSERT_EQUAL_UINT32(5, logger._time);
}

// --- pause(5)/resume(6) events must be excluded from the elapsed-time count ---

static void test_processSavedData_excludes_paused_interval(void) {
    TestableBrewLogger logger;
    logger.initProcessingResume();

    std::vector<uint8_t> buf;
    appendStartLog(buf, 1, 60, 0);
    appendEvent(buf, 1); // start timer
    for (int i = 0; i < 3; i++) appendTemperature(buf);
    appendEvent(buf, 5); // pause
    for (int i = 0; i < 4; i++) appendTemperature(buf); // ticks while paused, must not count
    appendEvent(buf, 6); // resume
    for (int i = 0; i < 2; i++) appendTemperature(buf);

    logger.processSavedData((char*)buf.data(), buf.size());
    logger.endProcessingResume();

    // 3 (before pause) + 2 (after resume) = 5; the 4 paused ticks are excluded
    TEST_ASSERT_EQUAL_UINT32(5, logger._time);
}

// --- StageTag updates _stage and RemoteEventBoilFinished(10) resets the timer ---

static void test_processSavedData_boil_finished_resets_timer(void) {
    TestableBrewLogger logger;
    logger.initProcessingResume();

    std::vector<uint8_t> buf;
    appendStartLog(buf, 1, 60, 0);
    appendEvent(buf, 1);
    for (int i = 0; i < 3; i++) appendTemperature(buf);
    appendEvent(buf, 10); // RemoteEventBoilFinished
    appendStage(buf, 5);

    logger.processSavedData((char*)buf.data(), buf.size());

    TEST_ASSERT_EQUAL(5, logger._stage);
    logger.endProcessingResume();
    // timer was reset by the boil-finished event and never restarted
    TEST_ASSERT_EQUAL_UINT32((uint32_t)INVALID_RECOVERY_TIME, logger._time);
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_processSavedData_parses_start_log_header);
    RUN_TEST(test_endProcessingResume_reports_invalid_when_never_started);
    RUN_TEST(test_processSavedData_computes_elapsed_time_from_temp_event);
    RUN_TEST(test_processSavedData_excludes_paused_interval);
    RUN_TEST(test_processSavedData_boil_finished_resets_timer);
    return UNITY_END();
}
