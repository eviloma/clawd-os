#include "storage.h"
#include <Arduino.h>
#include <FS.h>
#include <LittleFS.h>
#include <SD.h>
#include <SPI.h>
#include "board.h"

namespace {
SPIClass sd_spi(VSPI);
bool g_sd = false, g_lfs = false;
const char *kState = "/clawd/state.json";
const char *kStateTmp = "/clawd/state.tmp";
const char *kBackup = "/state.json";
const char *kBackupTmp = "/state.tmp";

bool write_atomic(fs::FS &fs, const char *path, const char *tmp, const std::string &data) {
    File f = fs.open(tmp, FILE_WRITE);
    if (!f) return false;
    size_t n = f.write(reinterpret_cast<const uint8_t *>(data.data()), data.size());
    f.close();
    if (n != data.size()) return false;
    fs.remove(path);
    return fs.rename(tmp, path);
}

std::string read_all(fs::FS &fs, const char *path, size_t max_len) {
    File f = fs.open(path, FILE_READ);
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
    sd_spi.begin(board::SD_SCLK, board::SD_MISO, board::SD_MOSI, board::SD_CS);
    g_sd = SD.begin(board::SD_CS, sd_spi, 20000000);
    if (g_sd) {
        SD.mkdir("/clawd");
        SD.mkdir("/clawd/photos");
        SD.mkdir("/clawd/assets");
    }
    // our partition is labelled "littlefs" (Arduino defaults to "spiffs")
    g_lfs = LittleFS.begin(true, "/littlefs", 10, "littlefs");
    return g_sd;
}

bool sd_ok() { return g_sd; }

bool save_state(const std::string &json, bool also_backup) {
    bool ok = false;
    if (g_sd) ok = write_atomic(SD, kState, kStateTmp, json);
    if ((also_backup || !ok) && g_lfs) ok = write_atomic(LittleFS, kBackup, kBackupTmp, json) || ok;
    return ok;
}

std::string load_state() {
    std::string s;
    if (g_sd) s = read_all(SD, kState, 64 * 1024);
    if (s.empty() && g_lfs) s = read_all(LittleFS, kBackup, 64 * 1024);
    return s;
}

bool write_file(const char *path, const uint8_t *data, size_t len) {
    if (!g_sd) return false;
    File f = SD.open(path, FILE_WRITE);
    if (!f) return false;
    size_t n = f.write(data, len);
    f.close();
    return n == len;
}

bool remove_file(const char *path) { return g_sd && SD.remove(path); }

std::string read_text(const char *path, size_t max_len) {
    if (!g_sd) return "";
    return read_all(SD, path, max_len);
}

void wipe_state() {
    if (g_sd) SD.remove(kState);
    if (g_lfs) LittleFS.remove(kBackup);
}

}  // namespace storage
