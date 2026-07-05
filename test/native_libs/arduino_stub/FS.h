// Minimal in-memory filesystem shim standing in for LittleFS/SPIFFS's FS.h
// on native (host) test builds. Only the subset used by automation.cpp and
// BrewLogger.h is implemented.
#pragma once

#include <Arduino.h> // real FS.h implementations pull the byte/etc typedefs in transitively
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

enum SeekMode { SeekSet = 0, SeekCur = 1, SeekEnd = 2 };

class FS;

class File {
public:
    File() : _data(nullptr), _pos(0) {}
    File(std::shared_ptr<std::vector<uint8_t>> data, bool append)
        : _data(data), _pos(append ? data->size() : 0) {}

    operator bool() const { return _data != nullptr; }

    size_t size() const { return _data ? _data->size() : 0; }

    size_t readBytes(char* buf, size_t len) { return read((uint8_t*)buf, len); }

    size_t read(uint8_t* buf, size_t len) {
        if (!_data) return 0;
        size_t avail = _data->size() > _pos ? _data->size() - _pos : 0;
        size_t n = len < avail ? len : avail;
        memcpy(buf, _data->data() + _pos, n);
        _pos += n;
        return n;
    }

    size_t write(const uint8_t* buf, size_t len) {
        if (!_data) return 0;
        if (_pos + len > _data->size()) _data->resize(_pos + len);
        memcpy(_data->data() + _pos, buf, len);
        _pos += len;
        return len;
    }

    size_t print(const char* s) {
        size_t l = strlen(s);
        return write((const uint8_t*)s, l);
    }

    bool seek(size_t pos, SeekMode mode = SeekSet) {
        if (!_data) return false;
        if (mode == SeekSet) _pos = pos;
        else if (mode == SeekCur) _pos += pos;
        else _pos = _data->size() - pos;
        return true;
    }

    void flush() {}
    void close() {}

private:
    std::shared_ptr<std::vector<uint8_t>> _data;
    size_t _pos;
};

class FS {
public:
    File open(const char* path, const char* mode) {
        std::string m(mode);
        auto it = _files.find(path);
        bool wantWrite = (m.find('w') != std::string::npos);
        bool append = (m.find('a') != std::string::npos);

        if (it == _files.end()) {
            if (!wantWrite && !append) return File(); // "r": missing file
            auto data = std::make_shared<std::vector<uint8_t>>();
            _files[path] = data;
            return File(data, false);
        }
        if (wantWrite && !append) {
            it->second->clear(); // truncate
        }
        return File(it->second, append);
    }

    bool exists(const char* path) { return _files.find(path) != _files.end(); }

    bool remove(const char* path) { return _files.erase(path) > 0; }

    bool rename(const char* from, const char* to) {
        auto it = _files.find(from);
        if (it == _files.end()) return false;
        _files[to] = it->second;
        _files.erase(it);
        return true;
    }

    bool mkdir(const char*) { return true; }

    // Test helper: seed/inspect files directly.
    void _setFileContent(const char* path, const std::string& content) {
        _files[path] = std::make_shared<std::vector<uint8_t>>(content.begin(), content.end());
    }
    std::string _getFileContent(const char* path) {
        auto it = _files.find(path);
        if (it == _files.end()) return std::string();
        return std::string(it->second->begin(), it->second->end());
    }
    void _reset() { _files.clear(); }

private:
    std::map<std::string, std::shared_ptr<std::vector<uint8_t>>> _files;
};
