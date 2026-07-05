// Fake hardware-adjacent globals needed to link native unit tests.
#include <Arduino.h>
#include <FS.h>
#include "TimeKeeper.h"

unsigned long g_fakeMillis = 0;

static FS g_nativeFS;
FS& FileSystem = g_nativeFS;

TimeKeeperClass TimeKeeper;
void TimeKeeperClass::begin(const char*, const char*, const char*) {}
void TimeKeeperClass::begin(bool) {}
time_t TimeKeeperClass::getTimeSeconds(void) { return 0; }
const char* TimeKeeperClass::getDateTimeStr(void) { return ""; }
void TimeKeeperClass::setCurrentTime(time_t) {}
