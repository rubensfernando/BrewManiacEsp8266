// Minimal Arduino core shim for native (host) unit tests.
// Only the subset actually exercised by ps.cpp / automation.cpp / BrewLogger.h.
#pragma once

#include <cstdint>
#include <cstring>
#include <cstdio>
#include <string>

typedef uint8_t byte;

#define PROGMEM
#define pgm_read_byte_near(addr) (*(const unsigned char*)(addr))
#define strcpy_P(dst, src) strcpy((dst), (src))
#define strlen_P(s) strlen(s)
#define memcpy_P(dst, src, n) memcpy((dst), (src), (n))

extern unsigned long g_fakeMillis;
inline unsigned long millis() { return g_fakeMillis; }

inline uint16_t word(uint8_t high, uint8_t low) { return ((uint16_t)high << 8) | low; }
inline uint8_t highByte(uint16_t w) { return (uint8_t)((w >> 8) & 0xFF); }
inline uint8_t lowByte(uint16_t w) { return (uint8_t)(w & 0xFF); }

class String {
public:
    String() {}
    String(const char* s) : _s(s ? s : "") {}
    String(const std::string& s) : _s(s) {}
    String(int v) { char buf[16]; snprintf(buf, sizeof(buf), "%d", v); _s = buf; }
    const char* c_str() const { return _s.c_str(); }
    size_t length() const { return _s.size(); }
    String& operator=(const char* s) { _s = s ? s : ""; return *this; }
private:
    std::string _s;
};
