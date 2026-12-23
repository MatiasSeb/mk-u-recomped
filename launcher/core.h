// What the launcher does without drawing: the player's disc, saved games, its own state, the game's log.
#pragma once
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

std::string to_utf8(const fs::path &p);
fs::path from_utf8(const std::string &s);

// ---- disc
struct Disc {
    bool ok = false;     // the exact disc this build was translated from
    std::string id, version, title;
    std::string error;   // for the player, when !ok
};
Disc probe_disc(const fs::path &iso);
// `name` like "PSP_GAME/PIC1.PNG". False when missing or damaged.
bool read_iso_file(const fs::path &iso, const char *name, std::vector<uint8_t> &out);
std::string sha1_hex(const std::vector<uint8_t> &data);

// ---- saved games
struct SaveInfo {
    std::string folder;
    uint64_t bytes = 0;
    time_t when = 0;
};
std::vector<SaveInfo> list_saves(const fs::path &savedata);
struct Backup {
    fs::path path;
    std::string name;  // folder name: date and time, "_auto" when made before restoring another
    size_t saves = 0;
};
std::vector<Backup> list_backups(const fs::path &dir);  // newest first
// Both return an error for the player, or "" when done.
std::string make_backup(const fs::path &savedata, const fs::path &backups, const char *suffix = "");
std::string restore_backup(const fs::path &backup, const fs::path &savedata, const fs::path &backups);

// ---- launcher state
struct State {
    std::string iso;
    long long last_played = 0, play_seconds = 0;
};
void load_state(const fs::path &file, State &s);
bool save_state(const fs::path &file, const State &s);

// Last `n` lines of the game's log that say something (disc reads and FPS left out).
std::string log_tail(const fs::path &log, size_t n);
