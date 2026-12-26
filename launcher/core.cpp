#include "core.h"

#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <cstring>
#include <deque>
#include <fstream>

std::string to_utf8(const fs::path &p) {
    auto u = p.u8string();
    return std::string(u.begin(), u.end());
}
fs::path from_utf8(const std::string &s) { return fs::u8path(s); }

// ---------------------------------------------------------------- disc

static const char k_disc_id[] = "ULUS10102", k_disc_version[] = "1.03";
static const char k_boot_sha1[] = "f7cbf2481d3ced20ba45aa683ed50b3db7124a86";  // same as tools/build_win.sh

std::string sha1_hex(const std::vector<uint8_t> &data) {
    uint8_t h[20];
    BCRYPT_ALG_HANDLE alg;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA1_ALGORITHM, nullptr, 0)) return "";
    LONG bad = BCryptHash(alg, nullptr, 0, (PUCHAR)data.data(), (ULONG)data.size(), h, sizeof h);
    BCryptCloseAlgorithmProvider(alg, 0);
    if (bad) return "";
    char s[41];
    for (int i = 0; i < 20; i++) snprintf(s + 2 * i, 3, "%02x", h[i]);
    return s;
}

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static bool read_at(std::ifstream &f, uint32_t sector, uint32_t size, uint32_t limit, std::vector<uint8_t> &out) {
    if (!size || size > limit) return false;  // sizes come from a file we do not trust
    out.resize(size);
    f.clear();
    f.seekg((std::streamoff)sector * 2048);
    f.read((char *)out.data(), size);
    return (uint32_t)f.gcount() == size;
}

bool read_iso_file(const fs::path &iso, const char *name, std::vector<uint8_t> &out) {
    std::ifstream f(iso, std::ios::binary);
    std::vector<uint8_t> d;
    if (!f || !read_at(f, 16, 2048, 2048, d) || memcmp(&d[1], "CD001", 5)) return false;
    uint32_t sector = le32(&d[156 + 2]), size = le32(&d[156 + 10]);
    for (const char *p = name;;) {
        size_t n = strcspn(p, "/");
        if (!read_at(f, sector, size, 1 << 20, d)) return false;
        bool found = false;
        for (size_t o = 0; o + 34 <= d.size() && !found;) {
            size_t len = d[o], nl = d[o + 32];
            if (!len) {  // records do not cross sectors
                o = (o / 2048 + 1) * 2048;
                continue;
            }
            if (len < 34 || o + len > d.size() || 33 + nl > len) return false;
            const char *rn = (const char *)&d[o + 33];
            size_t base = std::find(rn, rn + nl, ';') - rn;  // "NAME.EXT;1"
            if (base == n && !_strnicmp(rn, p, n)) {
                sector = le32(&d[o + 2]);
                size = le32(&d[o + 10]);
                found = true;
            }
            o += len;
        }
        if (!found) return false;
        if (!p[n]) return read_at(f, sector, size, 64 << 20, out);
        p += n + 1;
    }
}

static std::string sfo_text(const std::vector<uint8_t> &d, const char *key) {
    if (d.size() < 20 || memcmp(d.data(), "\0PSF", 4)) return "";
    uint64_t keys = le32(&d[8]), data = le32(&d[12]), n = le32(&d[16]);
    for (uint64_t i = 0; i < n && 20 + 16 * (i + 1) <= d.size(); i++) {
        const uint8_t *e = &d[20 + 16 * i];
        uint64_t k = keys + (e[0] | e[1] << 8), v = data + le32(e + 12);
        if (k + strlen(key) + 1 > d.size() || v >= d.size()) continue;
        if (!memcmp(&d[k], key, strlen(key) + 1)) return std::string((const char *)&d[v], strnlen((const char *)&d[v], d.size() - v));
    }
    return "";
}

Disc probe_disc(const fs::path &iso) {
    Disc r;
    std::vector<uint8_t> d;
    std::error_code ec;
    if (iso.empty() || !fs::is_regular_file(iso, ec)) {
        r.error = iso.empty() ? "Elige el ISO de tu copia del juego: PSP, versión USA (ULUS-10102 v1.03)." : "No encuentro el ISO: " + to_utf8(iso);
        return r;
    }
    if (!read_iso_file(iso, "PSP_GAME/PARAM.SFO", d)) {
        r.error = "Ese archivo no es un ISO de PSP. Los .cso y .chd hay que convertirlos a .iso.";
        return r;
    }
    r.id = sfo_text(d, "DISC_ID");
    r.version = sfo_text(d, "DISC_VERSION");
    r.title = sfo_text(d, "TITLE");
    if (r.id != k_disc_id || r.version != k_disc_version) {
        r.error = "Ese ISO es " + (r.title.empty() ? "otro juego" : r.title) + " (" + r.id + " v" + r.version +
                  "). Se necesita " + k_disc_id + " v" + k_disc_version + ".";
        return r;
    }
    if (!read_iso_file(iso, "PSP_GAME/SYSDIR/BOOT.BIN", d) || sha1_hex(d) != k_boot_sha1) {
        r.error = "El ISO es el correcto, pero su ejecutable no coincide: está dañado o modificado.";
        return r;
    }
    r.ok = true;
    return r;
}

// ---------------------------------------------------------------- saved games

static time_t mtime(const fs::path &p) {
    struct _stat64 st;
    return _wstat64(p.c_str(), &st) ? 0 : st.st_mtime;
}

std::vector<SaveInfo> list_saves(const fs::path &savedata) {
    std::vector<SaveInfo> v;
    std::error_code ec;
    for (const auto &e : fs::directory_iterator(savedata, ec)) {
        if (!e.is_directory(ec)) continue;
        SaveInfo s;
        s.folder = to_utf8(e.path().filename());
        for (const auto &f : fs::directory_iterator(e.path(), ec)) {
            if (!f.is_regular_file(ec)) continue;
            s.bytes += f.file_size(ec);
            s.when = std::max(s.when, mtime(f.path()));
        }
        if (s.bytes) v.push_back(s);
    }
    std::sort(v.begin(), v.end(), [](const SaveInfo &a, const SaveInfo &b) { return a.when > b.when; });
    return v;
}

std::vector<Backup> list_backups(const fs::path &dir) {
    std::vector<Backup> v;
    std::error_code ec;
    for (const auto &e : fs::directory_iterator(dir, ec)) {
        if (!e.is_directory(ec) || e.path().extension() == ".tmp") continue;
        Backup b{e.path(), to_utf8(e.path().filename()), list_saves(e.path()).size()};
        if (b.saves) v.push_back(b);
    }
    std::sort(v.begin(), v.end(), [](const Backup &a, const Backup &b) { return a.name > b.name; });
    return v;
}

// A copy that failed halfway never gets the final name.
static std::string copy_whole(const fs::path &from, const fs::path &to) {
    std::error_code ec, ig;
    fs::path tmp = to;
    tmp += ".tmp";
    fs::remove_all(tmp, ig);
    fs::create_directories(tmp.parent_path(), ig);
    fs::copy(from, tmp, fs::copy_options::recursive, ec);
    if (!ec)  // keep the dates: they say when each game was saved
        for (const auto &e : fs::recursive_directory_iterator(from, ig))
            if (e.is_regular_file(ig)) fs::last_write_time(tmp / e.path().lexically_relative(from), e.last_write_time(ig), ig);
    if (!ec) fs::rename(tmp, to, ec);
    if (!ec) return "";
    fs::remove_all(tmp, ig);
    return "No se pudo copiar a " + to_utf8(to) + " (error " + std::to_string(ec.value()) + ").";
}

std::string make_backup(const fs::path &savedata, const fs::path &backups, const char *suffix) {
    if (list_saves(savedata).empty()) return "Todavía no hay partidas guardadas.";
    time_t now = time(nullptr);
    char name[64];
    strftime(name, sizeof name, "%Y-%m-%d_%H-%M-%S", localtime(&now));
    fs::path to = backups / (std::string(name) + suffix);
    std::error_code ec;
    for (int k = 2; fs::exists(to, ec); k++) to = backups / (std::string(name) + "_" + std::to_string(k) + suffix);
    return copy_whole(savedata, to);
}

std::string restore_backup(const fs::path &backup, const fs::path &savedata, const fs::path &backups) {
    if (list_saves(backup).empty()) return "Ese respaldo está vacío.";
    std::string err;
    if (!list_saves(savedata).empty() && !(err = make_backup(savedata, backups, "_auto")).empty()) return err;
    fs::path fresh = savedata, old = savedata;
    fresh += ".nueva";
    old += ".vieja";
    std::error_code ec, ig;
    fs::remove_all(fresh, ig);
    fs::remove_all(old, ig);
    if (!(err = copy_whole(backup, fresh)).empty()) return err;
    if (fs::exists(savedata, ig)) fs::rename(savedata, old, ec);
    if (!ec) {
        fs::rename(fresh, savedata, ec);
        if (ec) fs::rename(old, savedata, ig);  // put the current ones back
    }
    fs::remove_all(ec ? fresh : old, ig);
    return ec ? "No se pudo restaurar: hay un archivo en uso. Tus partidas siguen como estaban." : "";
}

// ---------------------------------------------------------------- state and log

void load_state(const fs::path &file, State &s) {
    std::ifstream f(file);
    for (std::string l; std::getline(f, l);) {
        size_t eq = l.find('=');
        if (eq == std::string::npos) continue;
        std::string k = l.substr(0, eq), v = l.substr(eq + 1);
        if (k == "iso") s.iso = v;
        if (k == "last_played") s.last_played = atoll(v.c_str());
        if (k == "play_seconds") s.play_seconds = atoll(v.c_str());
    }
}

bool save_state(const fs::path &file, const State &s) {
    std::ofstream f(file, std::ios::trunc);
    f << "iso=" << s.iso << "\nlast_played=" << s.last_played << "\nplay_seconds=" << s.play_seconds << "\n";
    f.close();
    return !f.fail();
}

std::string log_tail(const fs::path &log, size_t n) {
    std::ifstream f(log);
    std::deque<std::string> q;
    for (std::string l; std::getline(f, l);) {
        if (l.find("UMD ") != std::string::npos || l.find(" fps") != std::string::npos || l.size() < 2) continue;
        q.push_back(l.substr(0, 300));
        if (q.size() > n) q.pop_front();
    }
    std::string s;
    for (auto &l : q) s += l + "\n";
    return s;
}
