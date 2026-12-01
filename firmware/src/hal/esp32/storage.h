// SD card + LittleFS: state file (D-47), photos, letter, assets.
#pragma once
#include <string>

namespace storage {
bool begin();          // mounts SD (optional) and LittleFS (formats on first boot)
bool sd_ok();
// Atomic write: tmp file + rename. Writes SD first, then the flash backup.
bool save_state(const std::string &json, bool also_backup);
std::string load_state();  // SD, else flash backup, else ""
bool write_file(const char *path, const uint8_t *data, size_t len);  // on SD
bool remove_file(const char *path);
std::string read_text(const char *path, size_t max_len);
void wipe_state();
}  // namespace storage
