#include "storage.h"
#include <Arduino.h>
#include <FS.h>
#include <LittleFS.h>

namespace {
bool g_lfs = false;
// Same names as the flash backup of the SD era, so a stored state survives D-77.
const char *kState = "/state.json";
const char *kStateTmp = "/state.tmp";

bool write_atomic(const char *path, const char *tmp, const uint8_t *data, size_t len) {
    File f = LittleFS.open(tmp, FILE_WRITE);
    if (!f) return false;
    size_t n = f.write(data, len);
    f.close();
    if (n != len) return false;
    LittleFS.remove(path);
    return LittleFS.rename(tmp, path);
}

std::string read_all(const char *path, size_t max_len) {
    File f = LittleFS.open(path, FILE_READ);
    if (!f) return "";
    size_t n = f.size();
    if (n > max_len) n = max_len;
    std::string s;
    s.resize(n);
    size_t got = f.read(reinterpret_cast<uint8_t *>(&s[0]), n);
    f.close();
    s.resize(got);
    return s;
}
}  // namespace

namespace storage {

bool begin() {
    // our partition is labelled "littlefs" (Arduino defaults to "spiffs")
    g_lfs = LittleFS.begin(true, "/littlefs", 4, "littlefs");
    return g_lfs;
}

bool save_state(const std::string &json) {
    return g_lfs && write_atomic(kState, kStateTmp, reinterpret_cast<const uint8_t *>(json.data()), json.size());
}

std::string load_state() { return g_lfs && LittleFS.exists(kState) ? read_all(kState, 64 * 1024) : ""; }

bool write_file(const char *path, const uint8_t *data, size_t len) {
    if (!g_lfs) return false;
    std::string tmp = std::string(path) + ".tmp";
    return write_atomic(path, tmp.c_str(), data, len);
}

std::string read_text(const char *path, size_t max_len) {
    return g_lfs && LittleFS.exists(path) ? read_all(path, max_len) : "";
}

void wipe_state() {
    if (!g_lfs) return;
    LittleFS.remove(kState);
}

}  // namespace storage
