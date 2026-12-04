// Internal flash (LittleFS): state file (D-47) and the Secret Santa letter.
// No SD card (D-77): it does not fit into the case.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string>

namespace storage {
bool begin();                              // mounts LittleFS (formats on first boot)
bool save_state(const std::string &json);  // atomic: tmp file + rename
std::string load_state();                  // "" if there is none
bool write_file(const char *path, const uint8_t *data, size_t len);
std::string read_text(const char *path, size_t max_len);
void wipe_state();                         // the state (the letter stays: it is part of the gift)
}  // namespace storage
