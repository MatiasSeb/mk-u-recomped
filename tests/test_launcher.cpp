// launcher/core.cpp and runtime/ui/settings.h: a made-up disc image, saved games and settings files.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

#include "../launcher/core.h"
#include "ui/settings.h"

static int g_failures;
static void check(bool ok, const char *what) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    g_failures += !ok;
}
static void put(const fs::path &p, const std::string &s) {
    if (p.has_parent_path()) fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << s;
}
static std::string get(const fs::path &p) {
    std::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}
static void w32(std::string &s, size_t o, uint32_t v) { for (int i = 0; i < 4; i++) s[o + i] = (char)(v >> 8 * i); }

static std::string record(const char *name, uint32_t sector, uint32_t size) {
    size_t n = strlen(name);
    std::string r((33 + n + 1) & ~1u, '\0');
    r[0] = (char)r.size();
    w32(r, 2, sector);
    w32(r, 10, size);
    r[32] = (char)n;
    memcpy(&r[33], name, n);
    return r;
}
static std::string sfo(const char *id, const char *version) {
    std::string keys("DISC_ID\0DISC_VERSION\0", 21), vals(32, '\0'), s(20 + 32, '\0');
    memcpy(&vals[0], id, strlen(id));
    memcpy(&vals[16], version, strlen(version));
    memcpy(&s[0], "\0PSF", 4);
    w32(s, 8, 52), w32(s, 12, 52 + 21), w32(s, 16, 2);
    w32(s, 20 + 12, 0);
    s[36] = 8;
    w32(s, 36 + 12, 16);
    return s + keys + vals;
}
// sector 16 volume, 17 root, 18 PSP_GAME, 19 SYSDIR, 20 PARAM.SFO, 21 BOOT.BIN
static std::string iso(const std::string &param, uint32_t root_size = 2048) {
    std::string d(22 * 2048, '\0');
    auto at = [&](int sector, const std::string &s) { memcpy(&d[sector * 2048], s.data(), s.size()); };
    at(16, "\1CD001");
    std::string root = record("\1", 17, root_size);
    memcpy(&d[16 * 2048 + 156], root.data(), root.size());
    at(17, record("OTHER", 1, 1) + record("PSP_GAME", 18, 2048));
    at(18, record("PARAM.SFO;1", 20, (uint32_t)param.size()) + record("SYSDIR", 19, 2048));
    at(19, record("BOOT.BIN", 21, 4));
    at(20, param);
    at(21, "boot");
    return d;
}

int main() {
    fs::path T = fs::temp_directory_path() / from_utf8("mku_test_launcher_\u00f1");
    fs::remove_all(T);

    put(T / "good.iso", iso(sfo("ULUS10102", "1.03")));
    std::vector<uint8_t> v;
    check(read_iso_file(T / "good.iso", "PSP_GAME/SYSDIR/BOOT.BIN", v) && std::string(v.begin(), v.end()) == "boot", "reads a file inside folders");
    check(!read_iso_file(T / "good.iso", "PSP_GAME/SYSDIR/NO.BIN", v), "a missing file is reported");
    check(sha1_hex({'a', 'b', 'c'}) == "a9993e364706816aba3e25717850c26c9cd0d89d", "sha1");
    Disc d = probe_disc(T / "good.iso");
    check(!d.ok && d.id == "ULUS10102" && d.version == "1.03" && d.error.find("ejecutable") != std::string::npos, "right disc, wrong executable");
    put(T / "other.iso", iso(sfo("ULUS10139", "1.00")));
    d = probe_disc(T / "other.iso");
    check(!d.ok && d.error.find("ULUS10139") != std::string::npos, "another game is named");
    put(T / "text.iso", "hello");
    check(!probe_disc(T / "text.iso").ok && !probe_disc(T / "none.iso").ok && !probe_disc("").ok, "not a disc, missing, not chosen");
    put(T / "huge.iso", iso("x", 0xFFFFFFFF));
    check(!probe_disc(T / "huge.iso").ok, "absurd sizes are refused");
    std::string cut = iso(sfo("ULUS10102", "1.03"));
    put(T / "cut.iso", cut.substr(0, 20 * 2048 + 10));
    check(!probe_disc(T / "cut.iso").ok, "a truncated image is refused");

    fs::path S = T / "SAVEDATA", B = T / "backups";
    check(list_saves(S).empty() && !make_backup(S, B).empty() && list_backups(B).empty(), "nothing to back up");
    put(S / "GAME0" / "DATA.BIN", "first");
    check(list_saves(S).size() == 1 && list_saves(S)[0].bytes == 5 && list_saves(S)[0].when > 0, "lists a save");
    check(make_backup(S, B).empty() && make_backup(S, B).empty() && list_backups(B).size() == 2, "two backups in one second");
    put(S / "GAME0" / "DATA.BIN", "second");
    put(S / "GAME1" / "DATA.BIN", "new");
    fs::path first = list_backups(B)[0].path;
    auto old = fs::file_time_type::clock::now() - std::chrono::hours(50);
    fs::last_write_time(first / "GAME0" / "DATA.BIN", old);
    time_t dated = list_saves(first)[0].when;
    check(restore_backup(first, S, B).empty() && get(S / "GAME0" / "DATA.BIN") == "first" && !fs::exists(S / "GAME1"), "restores exactly the backup");
    check(list_saves(S)[0].when == dated, "with the date it was saved on");
    bool kept = false;
    for (auto &b : list_backups(B)) kept |= b.name.find("_auto") != std::string::npos && get(b.path / "GAME0" / "DATA.BIN") == "second" && b.saves == 2;
    check(kept, "what it replaced is kept");
    {
        std::ofstream busy(S / "GAME0" / "DATA.BIN", std::ios::app);  // holds the folder: it cannot be renamed
        check(!restore_backup(first, S, B).empty() && get(S / "GAME0" / "DATA.BIN") == "first", "a failed restore changes nothing");
    }
    fs::create_directories(B / "empty");
    check(!restore_backup(B / "empty", S, B).empty() && list_saves(S).size() == 1, "an empty backup is refused");

    State a, b;
    a.iso = "D:\\Juegos=x\\\u00f1.iso", a.last_played = 5, a.play_seconds = 70;
    check(save_state(T / "l.cfg", a), "state saved");
    load_state(T / "l.cfg", b);
    check(b.iso == a.iso && b.last_played == 5 && b.play_seconds == 70, "state read back");
    put(T / "log", "UMD READ 1\nt=3 game 60 fps\none\ntwo\nthree\n");
    check(log_tail(T / "log", 2) == "two\nthree\n", "the log without its noise");

    fs::current_path(T);
    Settings s = SETTINGS_DEFAULTS;
    settings_load(&s, "none.cfg");
    check(s.width == 960 && s.volume == 100, "no file: defaults");
    put("old.cfg", "scale=3 gpu=0\n");
    settings_load(&s, "old.cfg");
    check(s.scale == 3 && !s.gpu && s.width == 960 && s.volume == 100, "file from before the launcher");
    put("bad.cfg", "scale=99 width=-5 volume=900 gpu nonsense=1 fps=x display=1");
    settings_load(&s, "bad.cfg");
    check(s.scale == 4 && s.width == 480 && s.volume == 100 && s.display == 1 && !s.fps, "bad values are kept in range");
    s.fullscreen = 1, s.volume = 35;
    Settings r = SETTINGS_DEFAULTS;
    check(settings_save(&s, "new.cfg"), "settings saved");
    {
        std::ifstream f("new.cfg");  // RecompLauncher edits it line by line
        std::string l;
        int lines = 0;
        for (; std::getline(f, l); lines++) check(l.find(' ') == l.npos && l.find('=') != l.npos, "one key=value per line");
        check(lines == 7, "every setting has its line");
    }
    settings_load(&r, "new.cfg");
    check(!memcmp(&r, &s, sizeof r), "settings read back");

    fs::current_path(T.parent_path());
    fs::remove_all(T);
    printf(g_failures ? "%d FAILED\n" : "all passed\n", g_failures);
    return g_failures != 0;
}
