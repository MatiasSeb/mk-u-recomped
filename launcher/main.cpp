// Launcher of MK Unchained: settings, controls, saved games and the disc, then starts mku.exe and waits for it.
// Controls are the game's own code (runtime/ui/input.cpp), so both always agree on the file and the defaults.
#include <SDL.h>
#include <SDL_syswm.h>
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <GL/gl.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <cstdlib>
#include <cstring>

#include "../runtime/ui/input.h"
#include "../runtime/ui/settings.h"
#include "../third_party/imgui/backends/imgui_impl_opengl3.h"
#include "../third_party/imgui/backends/imgui_impl_sdl2.h"
#include "../third_party/imgui/imgui.h"
#include "../third_party/imgui/imgui_internal.h"
#include "core.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STB_IMAGE_STATIC
#include "../third_party/stb/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "../third_party/stb/stb_image_write.h"
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

extern "C" void web_persist(void) {}

// ---------------------------------------------------------------- look (sizes in logical pixels, times `ui`)

static float ui = 1.f;
static const ImVec4 k_text(0.93f, 0.94f, 0.91f, 1), k_muted(0.67f, 0.73f, 0.71f, 1), k_gold(0.95f, 0.70f, 0.28f, 1),
    k_ok(0.50f, 0.85f, 0.60f, 1), k_warn(0.98f, 0.58f, 0.38f, 1);
static const ImU32 k_surface = IM_COL32(8, 13, 13, 222), k_rail = IM_COL32(5, 9, 9, 205), k_line = IM_COL32(120, 150, 145, 45);
static ImFont *f_body, *f_small, *f_head, *f_big;

static void apply_style() {
    ImGui::StyleColorsDark();
    ImGuiStyle &s = ImGui::GetStyle();
    s = ImGuiStyle();
    ImGui::StyleColorsDark(&s);
    s.WindowBorderSize = s.FrameBorderSize = 0;
    s.FrameRounding = s.PopupRounding = s.GrabRounding = 4;
    s.WindowPadding = ImVec2(0, 0);
    s.FramePadding = ImVec2(12, 9);
    s.ItemSpacing = ImVec2(10, 10);
    s.ItemInnerSpacing = ImVec2(10, 6);
    s.ScrollbarSize = 12;
    s.GrabMinSize = 14;
    s.ScaleAllSizes(ui);
    ImVec4 *c = s.Colors;
    c[ImGuiCol_Text] = k_text;
    c[ImGuiCol_TextDisabled] = k_muted;
    c[ImGuiCol_WindowBg] = c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_PopupBg] = ImVec4(0.045f, 0.07f, 0.07f, 0.99f);
    c[ImGuiCol_Border] = ImVec4(0.47f, 0.59f, 0.57f, 0.25f);
    c[ImGuiCol_FrameBg] = c[ImGuiCol_Button] = ImVec4(0.16f, 0.22f, 0.22f, 0.85f);
    c[ImGuiCol_FrameBgHovered] = c[ImGuiCol_ButtonHovered] = ImVec4(0.23f, 0.31f, 0.30f, 0.95f);
    c[ImGuiCol_FrameBgActive] = c[ImGuiCol_ButtonActive] = ImVec4(0.29f, 0.38f, 0.37f, 1);
    c[ImGuiCol_Header] = ImVec4(0.95f, 0.70f, 0.28f, 0.20f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.95f, 0.70f, 0.28f, 0.28f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.95f, 0.70f, 0.28f, 0.38f);
    c[ImGuiCol_SliderGrab] = c[ImGuiCol_CheckMark] = k_gold;
    c[ImGuiCol_SliderGrabActive] = ImVec4(1, 0.80f, 0.42f, 1);
    c[ImGuiCol_NavCursor] = k_gold;
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, 0.65f);
}

static ImFont *font(const char *file, float px) {
    std::string dir = getenv("WINDIR") ? getenv("WINDIR") : "C:\\Windows";
    ImGuiIO &io = ImGui::GetIO();
    for (const char *name : {file, "segoeui.ttf"}) {
        std::string p = dir + "\\Fonts\\" + name;
        if (GetFileAttributesA(p.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        if (ImFont *f = io.Fonts->AddFontFromFileTTF(p.c_str(), std::round(px * ui))) return f;
    }
    return io.Fonts->AddFontDefault();
}

struct Texture {
    GLuint id = 0;
    int w = 0, h = 0;
};
// The picture comes from the player's disc; none is stored here.
static Texture disc_texture(const fs::path &iso, const char *name) {
    Texture t;
    std::vector<uint8_t> d;
    if (!read_iso_file(iso, name, d)) return t;
    int n;
    uint8_t *px = stbi_load_from_memory(d.data(), (int)d.size(), &t.w, &t.h, &n, 4);
    if (!px) return Texture();
    glGenTextures(1, &t.id);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, t.w, t.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    stbi_image_free(px);
    return t;
}

// ---------------------------------------------------------------- state

enum Page { P_HOME, P_VIDEO, P_CONTROLS, P_SAVES, P_TEXTURES, P_GAME, P_COUNT };
static const char *k_pages[P_COUNT] = {"Inicio", "Imagen y sonido", "Controles", "Partidas", "Texturas", "Disco y ayuda"};

// Handed out as a zip (motor/ next to the launcher) the game is built here from the player's disc, into juego/.
// In the repository, tools/build_win.sh builds it.
static bool g_packaged, g_installed;
static fs::path g_repo, g_run, g_exe, g_image, g_savedata, g_backups, g_textures;
static SDL_Window *g_win;
static int g_page;
static State g_state;
static Settings g_set = SETTINGS_DEFAULTS;
static Disc g_disc;
static Texture g_backdrop, g_logo;
static HANDLE g_game;           // running game, launcher hidden
static ULONGLONG g_game_start;
static std::string g_toast;
static bool g_toast_bad;
static Uint32 g_toast_until;
static HANDLE g_inst, g_inst_job, g_inst_out;  // installation under way
static int g_inst_pct;
static std::string g_inst_step, g_inst_line, g_inst_log;
static std::string g_crash;     // details of the last run when it ended badly
static const char *g_crash_title, *g_crash_help;
static fs::path g_crash_log;
static bool g_open_crash;
static std::vector<SaveInfo> g_saves;
static std::vector<Backup> g_baks;
static std::string g_restore;   // backup waiting for confirmation
static int g_cap_action = -1;   // control being changed
static bool g_cap_pad, g_cap_armed, g_quit;
static bool g_mute_input;       // until every button is released

static void toast(const std::string &s, bool bad = false) {
    g_toast = s;
    g_toast_bad = bad;
    g_toast_until = SDL_GetTicks() + (bad ? 9000 : 4500);
}

static std::string win_error(DWORD e) {
    wchar_t *m = nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, e, 0,
                   (wchar_t *)&m, 0, nullptr);
    std::string s = m ? to_utf8(fs::path(m)) : "error " + std::to_string(e);
    LocalFree(m);
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
    return s;
}

static void refresh_saves() {
    g_saves = list_saves(g_savedata);
    g_baks = list_backups(g_backups);
}

static void save_video() {
    if (!settings_save(&g_set, SETTINGS_FILE)) toast("No se pudieron guardar los ajustes en " + to_utf8(g_run / SETTINGS_FILE), true);
}

static void remember() {
    if (!save_state(g_run / "launcher.cfg", g_state)) toast("No se pudo escribir " + to_utf8(g_run / "launcher.cfg"), true);
}

static void load_disc() {
    g_disc = probe_disc(from_utf8(g_state.iso));
    for (Texture *t : {&g_backdrop, &g_logo}) {
        if (t->id) glDeleteTextures(1, &t->id);
        *t = Texture();
    }
    if (!g_disc.ok) return;
    g_backdrop = disc_texture(from_utf8(g_state.iso), "PSP_GAME/PIC1.PNG");
    g_logo = disc_texture(from_utf8(g_state.iso), "PSP_GAME/PIC0.PNG");
}

static std::string file_text(const fs::path &p) {
    std::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}

// A newer motor/ over an older juego/ has to build it again.
static void check_installed() {
    std::error_code ec;
    g_installed = fs::exists(g_exe, ec) && fs::exists(g_image, ec) &&
                  file_text(g_repo / "juego/version.txt") == file_text(g_repo / "motor/version.txt");
}

static std::string missing() {
    std::error_code ec;
    if (g_packaged) return !g_disc.ok ? g_disc.error : g_installed ? "" : "Falta instalar el juego: usa INSTALAR en Inicio.";
    if (!fs::exists(g_exe, ec) || !fs::exists(g_image, ec))
        return "Falta compilar el juego: ejecuta tools/build_win.sh en Git Bash.";
    return g_disc.error;
}

static HWND hwnd() {
    SDL_SysWMinfo i;
    SDL_VERSION(&i.version);
    return SDL_GetWindowWMInfo(g_win, &i) ? i.info.win.window : nullptr;
}

static void open_path(const fs::path &p) {
    std::error_code ec;
    if (!p.has_extension()) fs::create_directories(p, ec);
    if ((INT_PTR)ShellExecuteW(nullptr, L"open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL) <= 32)
        toast("No se pudo abrir " + to_utf8(p), true);
}

static void pick_iso() {
    wchar_t buf[2048] = L"";
    fs::path dir = from_utf8(g_state.iso).parent_path();
    OPENFILENAMEW o = {};
    o.lStructSize = sizeof o;
    o.hwndOwner = hwnd();
    o.lpstrFilter = L"ISO de PSP (*.iso)\0*.iso\0Todos los archivos\0*.*\0";
    o.lpstrFile = buf;
    o.nMaxFile = 2048;
    o.lpstrInitialDir = dir.empty() ? nullptr : dir.c_str();
    o.lpstrTitle = L"Elige tu ISO de Mortal Kombat: Unchained";
    o.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&o)) return;
    Disc d = probe_disc(buf);
    if (!d.ok) return toast(d.error, true);  // keep the one that works
    g_state.iso = to_utf8(fs::path(buf));
    remember();
    load_disc();
    toast("Disco verificado");
}

// ---------------------------------------------------------------- running the game

static bool game_running() {  // also one started without the launcher
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W e = {};
    e.dwSize = sizeof e;
    bool found = false;
    for (BOOL ok = Process32FirstW(snap, &e); ok && !found; ok = Process32NextW(snap, &e))
        found = !_wcsicmp(e.szExeFile, g_exe.filename().c_str());
    CloseHandle(snap);
    return found;
}

// mku.exe receives its arguments in the system code page: a path it cannot write goes as its short name.
static bool narrow_ok(const std::wstring &s) {
    BOOL lost = FALSE;
    if (GetACP() == CP_UTF8) return true;
    WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, s.c_str(), -1, nullptr, 0, nullptr, &lost);
    return !lost;
}

static void play() {
    std::string why = missing();
    if (!why.empty()) return toast(why, true);
    if (game_running()) return toast("El juego ya está abierto.", true);
    std::wstring iso = from_utf8(g_state.iso).wstring();
    if (!narrow_ok(iso)) {
        wchar_t s[2048];
        DWORD n = GetShortPathNameW(iso.c_str(), s, 2048);
        if (!n || n >= 2048 || !narrow_ok(s)) return toast("La ruta del ISO tiene letras que el juego no puede leer. Muévelo a otra carpeta.", true);
        iso = s;
    }
    SECURITY_ATTRIBUTES sa = {sizeof sa, nullptr, TRUE};
    HANDLE log = CreateFileW((g_run / "jugar.log").c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    STARTUPINFOW si = {};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdError = si.hStdOutput = log;
    PROCESS_INFORMATION pi = {};
    std::error_code ec;
    std::wstring image = fs::relative(g_image, g_run, ec).wstring();  // no accents from the folder it was unzipped in
    std::wstring cmd = L"\"" + g_exe.wstring() + L"\" \"" + image + L"\" \"" + iso + L"\"";
    BOOL ok = CreateProcessW(g_exe.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, g_run.c_str(), &si, &pi);
    DWORD err = GetLastError();
    if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
    if (!ok) return toast("No se pudo iniciar el juego: " + win_error(err), true);
    CloseHandle(pi.hThread);
    g_game = pi.hProcess;
    g_game_start = GetTickCount64();
    g_state.last_played = time(nullptr);
    remember();
    SDL_HideWindow(g_win);
}

static void game_ended() {
    DWORD code = 0;
    GetExitCodeProcess(g_game, &code);
    CloseHandle(g_game);
    g_game = nullptr;
    g_state.play_seconds += (long long)(GetTickCount64() - g_game_start) / 1000;
    remember();
    settings_load(&g_set, SETTINGS_FILE);  // F1 may have changed them
    input_load();
    refresh_saves();
    if (code) {
        char head[64];
        snprintf(head, sizeof head, "Código de salida: %lu\n\n", code);
        g_crash = head + log_tail(g_run / "jugar.log", 14);
        g_crash_title = "El juego se cerró por un error";
        g_crash_help = "Lo último que guardaste sigue ahí. Si se repite en el mismo lugar, copia este detalle.";
        g_crash_log = g_run / "jugar.log";
        g_open_crash = true;
    }
    SDL_ShowWindow(g_win);
    SDL_RaiseWindow(g_win);
    g_mute_input = true;
}

// ---------------------------------------------------------------- building the game from the disc

static void install_cancel() {
    TerminateJobObject(g_inst_job, 1);  // Python and every compiler it started; wait for all, they hold files in armando/
    JOBOBJECT_BASIC_ACCOUNTING_INFORMATION left = {};
    for (int i = 0; i < 250; i++, Sleep(20))
        if (!QueryInformationJobObject(g_inst_job, JobObjectBasicAccountingInformation, &left, sizeof left, nullptr) || !left.ActiveProcesses) break;
    CloseHandle(g_inst_job);
    CloseHandle(g_inst);
    CloseHandle(g_inst_out);
    g_inst = nullptr;
    std::error_code ec;
    for (int i = 0; i < 100; i++, Sleep(20)) {  // Windows lets go of the files of an ended process a moment later
        fs::remove_all(g_repo / "juego/armando", ec);
        if (!ec) break;
    }
}

static void install() {
    if (game_running()) return toast("Cierra el juego antes de instalar.", true);
    fs::path out = g_repo / "juego", tmp = out / "armando", boot = tmp / "BOOT.BIN";
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp, ec);
    if (ec) return toast("No se puede escribir en " + to_utf8(g_repo) + ". Mueve la carpeta del juego a otro lugar, por ejemplo Documentos.", true);
    if (fs::space(out, ec).available < 400ull << 20) return toast("Falta espacio en el disco: se necesitan 400 MB libres.", true);
    std::vector<uint8_t> data;
    if (!read_iso_file(from_utf8(g_state.iso), "PSP_GAME/SYSDIR/BOOT.BIN", data)) return toast("No se pudo leer el ISO.", true);
    std::ofstream f(boot, std::ios::binary);
    f.write((const char *)data.data(), (std::streamsize)data.size());
    f.close();
    if (!f) return toast("No se pudo copiar el ejecutable del disco.", true);

    SECURITY_ATTRIBUTES sa = {sizeof sa, nullptr, TRUE};
    HANDLE w = nullptr;
    if (!CreatePipe(&g_inst_out, &w, &sa, 1 << 16)) return toast("No se pudo iniciar la instalación: " + win_error(GetLastError()), true);
    SetHandleInformation(g_inst_out, HANDLE_FLAG_INHERIT, 0);
    g_inst_job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li = {};
    li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(g_inst_job, JobObjectExtendedLimitInformation, &li, sizeof li);
    STARTUPINFOW si = {};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = si.hStdError = w;
    PROCESS_INFORMATION pi = {};
    fs::path py = g_repo / "motor/python/python.exe";
    py.make_preferred();
    std::wstring cmd = L"\"" + py.wstring() + L"\" \"" + (g_repo / "motor/instalar.py").wstring() + L"\" \"" + boot.wstring() + L"\" \"" + out.wstring() + L"\"";
    BOOL ok = CreateProcessW(py.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, out.c_str(), &si, &pi);
    DWORD err = GetLastError();
    CloseHandle(w);
    if (!ok) {
        CloseHandle(g_inst_out);
        CloseHandle(g_inst_job);
        return toast("No se pudo iniciar la instalación: " + win_error(err), true);
    }
    AssignProcessToJobObject(g_inst_job, pi.hProcess);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    g_inst = pi.hProcess;
    g_inst_pct = 0;
    g_inst_step = "Preparando...";
    g_inst_line.clear();
    g_inst_log.clear();
    g_page = P_HOME;
}

static void install_poll() {
    bool ended = WaitForSingleObject(g_inst, 0) == WAIT_OBJECT_0;  // before reading: nothing is written after it
    char buf[4096];
    DWORD have = 0, n = 0;
    while (PeekNamedPipe(g_inst_out, nullptr, 0, nullptr, &have, nullptr) && have && ReadFile(g_inst_out, buf, sizeof buf, &n, nullptr) && n)
        for (DWORD i = 0; i < n; i++) {
            if (buf[i] == '\r') continue;
            if (buf[i] != '\n') {
                g_inst_line += buf[i];
                continue;
            }
            int pct, at = 0;
            if (sscanf(g_inst_line.c_str(), "%d %n", &pct, &at) == 1 && at) g_inst_pct = pct, g_inst_step = g_inst_line.substr(at);
            g_inst_log += g_inst_line + "\n";
            g_inst_line.clear();
        }
    if (!ended) return;
    DWORD code = 1;
    GetExitCodeProcess(g_inst, &code);
    install_cancel();
    std::ofstream(g_run / "instalar.log", std::ios::binary) << g_inst_log << g_inst_line;
    check_installed();
    if (!code && g_installed) return toast("Listo: ya puedes jugar.");
    g_crash = log_tail(g_run / "instalar.log", 30);
    g_crash_title = "No se pudo instalar el juego";
    g_crash_help = "Prueba otra vez. Si el antivirus bloqueó algo, permite la carpeta del juego. Si se repite, copia este detalle.";
    g_crash_log = g_run / "instalar.log";
    g_open_crash = true;
}

static std::string make_shortcut(const fs::path &dir) {
    wchar_t self[2048];
    GetModuleFileNameW(nullptr, self, 2048);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IShellLinkW *l = nullptr;
    IPersistFile *f = nullptr;
    HRESULT r = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void **)&l);
    if (SUCCEEDED(r)) {
        l->SetPath(self);
        l->SetWorkingDirectory(fs::path(self).parent_path().c_str());
        l->SetDescription(L"Mortal Kombat: Unchained");
        if (SUCCEEDED(r = l->QueryInterface(IID_IPersistFile, (void **)&f))) {
            r = f->Save((dir / "MK Unchained.lnk").c_str(), TRUE);
            f->Release();
        }
        l->Release();
    }
    return SUCCEEDED(r) ? "" : win_error((DWORD)r);
}

// ---------------------------------------------------------------- widgets

static void small_text(const char *s, ImVec4 c = k_muted) {
    ImGui::PushFont(f_small);
    ImGui::PushStyleColor(ImGuiCol_Text, c);
    ImGui::TextWrapped("%s", s);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

static void heading(const char *s) {
    if (ImGui::GetCursorPosY() > 30 * ui) ImGui::Dummy(ImVec2(0, 8 * ui));
    ImGui::PushFont(f_head);
    ImGui::TextUnformatted(s);
    ImGui::PopFont();
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddLine(p, ImVec2(p.x + ImGui::GetContentRegionAvail().x, p.y), k_line);
    ImGui::Dummy(ImVec2(0, 4 * ui));
}

// Label and help on the left; the control that follows goes on the right.
static float g_row_y;
static void row(const char *label, const char *help) {
    float w = ImGui::GetContentRegionAvail().x, x = ImGui::GetCursorPosX(), left = w * 0.54f;
    float y = ImGui::GetCursorPosY();
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(x + left - 24 * ui);
    ImGui::TextUnformatted(label);
    ImGui::PopTextWrapPos();
    if (help) {
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 6 * ui);
        ImGui::PushFont(f_small);
        ImGui::PushTextWrapPos(x + left - 24 * ui);
        ImGui::TextColored(k_muted, "%s", help);
        ImGui::PopTextWrapPos();
        ImGui::PopFont();
    }
    ImGui::EndGroup();
    g_row_y = ImGui::GetCursorPosY() + 6 * ui;
    ImGui::SetCursorPos(ImVec2(x + left, y));
    ImGui::SetNextItemWidth(w - left);
}
static void row_end() {
    float y = std::max(g_row_y, ImGui::GetCursorPosY() + 6 * ui);
    ImGui::SetCursorPosY(y);
    ImGui::Dummy(ImVec2(0, 0));
}
static bool row_combo(const char *label, const char *help, int *v, const char *const *items, int n) {
    row(label, help);
    ImGui::PushID(label);
    bool ch = ImGui::Combo("##c", v, items, n);
    ImGui::PopID();
    row_end();
    return ch;
}
static bool row_check(const char *label, const char *help, int *v) {
    row(label, help);
    bool b = *v != 0;
    ImGui::PushID(label);
    bool ch = ImGui::Checkbox(b ? "Activado" : "Desactivado", &b);
    ImGui::PopID();
    row_end();
    *v = b;
    return ch;
}

static bool gold_button(const char *label, ImVec2 size, ImFont *font) {
    ImGui::PushStyleColor(ImGuiCol_Button, k_gold);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1, 0.79f, 0.40f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.85f, 0.60f, 0.20f, 1));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.09f, 0.06f, 0.02f, 1));
    ImGui::PushStyleColor(ImGuiCol_NavCursor, k_text);
    ImGui::PushFont(font);
    bool r = ImGui::Button(label, size);
    ImGui::PopFont();
    ImGui::PopStyleColor(5);
    return r;
}

static std::string when_text(long long t, const char *fmt = "%d-%m-%Y %H:%M") {
    time_t v = (time_t)t;
    char s[64];
    strftime(s, sizeof s, fmt, localtime(&v));
    return s;
}
static std::string played_text() {
    if (!g_state.last_played) return "Nunca jugado";
    long long m = g_state.play_seconds / 60;
    std::string t = m < 1 ? "menos de 1 min" : m < 60 ? std::to_string(m) + " min" : std::to_string(m / 60) + " h " + std::to_string(m % 60) + " min";
    return "Último: " + when_text(g_state.last_played) + "   ·   Jugado: " + t;
}

// ---------------------------------------------------------------- pages

static void page_home() {
    float h = ImGui::GetContentRegionAvail().y;
    if (g_logo.id) {
        // the drawing takes x 15-195, y 10-165 of a 310x180 picture; centred over the button
        float k = std::min(2 * ui, h * 0.5f / 155), w = 180 * k;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(-36 * ui, (300 * ui - w) / 2));
        ImGui::Image((ImTextureID)(intptr_t)g_logo.id, ImVec2(w, 155 * k), ImVec2(15.f / g_logo.w, 10.f / g_logo.h),
                     ImVec2(195.f / g_logo.w, 165.f / g_logo.h));
    } else {
        ImGui::Dummy(ImVec2(0, h * 0.25f));
        ImGui::PushFont(f_big);
        ImGui::TextUnformatted("Mortal Kombat: Unchained");
        ImGui::PopFont();
    }
    std::string why = missing();
    if (g_inst) {
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, k_gold);
        ImGui::ProgressBar(g_inst_pct / 100.f, ImVec2(420 * ui, 26 * ui), "");
        ImGui::PopStyleColor();
        ImGui::Text("%d%%   %s", g_inst_pct, g_inst_step.c_str());
        small_text("Puedes seguir usando el PC. Mientras, revisa los controles o la imagen.");
        if (ImGui::Button("Cancelar")) install_cancel();
    } else if (g_packaged && g_disc.ok && !g_installed) {
        std::error_code ec;
        if (gold_button(fs::exists(g_exe, ec) ? "ACTUALIZAR" : "INSTALAR", ImVec2(300 * ui, 62 * ui), f_big)) install();
        ImGui::SetItemDefaultFocus();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 480 * ui);
        ImGui::TextUnformatted("Tu disco es el correcto. El juego se arma en tu PC a partir de él: toma unos minutos y se hace una sola vez.");
        ImGui::PopTextWrapPos();
    } else if (why.empty()) {
        if (gold_button("JUGAR", ImVec2(300 * ui, 62 * ui), f_big)) play();
        ImGui::SetItemDefaultFocus();
        ImGui::Dummy(ImVec2(0, 2 * ui));
        ImGui::TextUnformatted(played_text().c_str());
        if (!g_saves.empty()) small_text(("Partida guardada: " + when_text((long long)g_saves[0].when)).c_str());
    } else {
        ImGui::PushStyleColor(ImGuiCol_Text, g_state.iso.empty() ? k_text : k_warn);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 480 * ui);
        ImGui::TextUnformatted(why.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        if (!g_disc.ok && gold_button("Elegir ISO...", ImVec2(220 * ui, 46 * ui), f_head)) pick_iso();
    }
    ImGui::PushFont(f_small);
    static const char *hint = "En el juego:  F1 ajustes   ·   F11 pantalla completa   ·   F2 FPS   ·   Esc cierra el juego sin preguntar";
    float y = ImGui::GetWindowHeight() - ImGui::CalcTextSize(hint, nullptr, false, ImGui::GetContentRegionAvail().x).y - 26 * ui;
    if (y > ImGui::GetCursorPosY()) ImGui::SetCursorPosY(y);
    ImGui::TextWrapped("%s", hint);
    ImGui::PopFont();
}

static void page_video() {
    bool ch = false;
    heading("Gráficos");
    static const char *rend[] = {"Procesador (software)", "Tarjeta gráfica (OpenGL)"};
    ch |= row_combo("Renderizador", "La tarjeta gráfica es el recomendado. Usa el otro solo si ves errores.", &g_set.gpu, rend, 2);
    static const char *res[] = {"1x  ·  480x272 (PSP)", "2x  ·  960x544", "3x  ·  1440x816", "4x  ·  1920x1088"};
    int s = g_set.scale - 1;
    if (row_combo("Resolución interna", g_set.gpu ? "Con cuánto detalle se dibuja el juego. 4x es lo más nítido."
                                                  : "Con el procesador, subirla puede bajar los FPS.", &s, res, 4)) {
        g_set.scale = s + 1;
        ch = true;
    }
    heading("Pantalla");
    ch |= row_check("Pantalla completa", "F11 o Alt+Enter la cambian dentro del juego.", &g_set.fullscreen);
    static const int widths[] = {480, 960, 1280, 1440, 1600, 1920, 2560};
    char wl[7][32];
    const char *wp[7];
    int wi = 0;
    for (int i = 0; i < 7; i++) {
        snprintf(wl[i], sizeof wl[i], "%dx%d", widths[i], widths[i] * 272 / 480);
        wp[i] = wl[i];
        if (std::abs(widths[i] - g_set.width) < std::abs(widths[wi] - g_set.width)) wi = i;
    }
    ImGui::BeginDisabled(g_set.fullscreen);
    if (row_combo("Tamaño de la ventana", nullptr, &wi, wp, 7)) {
        g_set.width = widths[wi];
        ch = true;
    }
    ImGui::EndDisabled();
    int nd = std::min(SDL_GetNumVideoDisplays(), 8);
    if (nd > 1) {
        char dl[8][64];
        const char *dp[8];
        for (int i = 0; i < nd; i++) {
            SDL_Rect r = {};
            SDL_GetDisplayBounds(i, &r);
            snprintf(dl[i], sizeof dl[i], "Monitor %d  ·  %dx%d%s", i + 1, r.w, r.h, i ? "" : "  (principal)");
            dp[i] = dl[i];
        }
        int d = g_set.display < nd ? g_set.display : 0;
        if (row_combo("Monitor", nullptr, &d, dp, nd)) {
            g_set.display = d;
            ch = true;
        }
    }
    ch |= row_check("Mostrar FPS", "Las peleas van a 50 y Konquest a 60: es lo normal.", &g_set.fps);
    heading("Sonido");
    row("Volumen", nullptr);
    ImGui::SliderInt("##vol", &g_set.volume, 0, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemDeactivatedAfterEdit()) ch = true;
    row_end();
    if (ImGui::Button("Valores por defecto")) {
        g_set = Settings SETTINGS_DEFAULTS;
        ch = true;
    }
    if (ch) {
        save_video();
        if (!g_toast_bad || SDL_GetTicks() > g_toast_until) toast("Guardado. Se aplica al abrir el juego.");
    }
}

// Order and names shown; the PSP symbols are drawn (fonts lack some of them).
static const struct { int a; const char *name; } k_rows[A_COUNT] = {
    {A_CROSS, "Equis"}, {A_CIRCLE, "Círculo"}, {A_SQUARE, "Cuadrado"}, {A_TRIANGLE, "Triángulo"}, {A_L, "L"}, {A_R, "R"},
    {A_START, "Start"}, {A_SELECT, "Select"}, {A_UP, "Cruceta arriba"}, {A_DOWN, "Cruceta abajo"}, {A_LEFT, "Cruceta izquierda"},
    {A_RIGHT, "Cruceta derecha"}, {A_STICK_UP, "Palanca arriba"}, {A_STICK_DOWN, "Palanca abajo"},
    {A_STICK_LEFT, "Palanca izquierda"}, {A_STICK_RIGHT, "Palanca derecha"}};

static const char *row_name(int a) {
    for (auto &r : k_rows)
        if (r.a == a) return r.name;
    return "";
}

static void symbol(int a, ImVec2 c, float r) {
    ImDrawList *d = ImGui::GetWindowDrawList();
    float t = 2 * ui;
    if (a == A_CROSS) {
        ImU32 k = IM_COL32(135, 170, 240, 255);
        d->AddLine(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), k, t);
        d->AddLine(ImVec2(c.x - r, c.y + r), ImVec2(c.x + r, c.y - r), k, t);
    } else if (a == A_CIRCLE) d->AddCircle(c, r * 1.1f, IM_COL32(240, 120, 120, 255), 0, t);
    else if (a == A_SQUARE) d->AddRect(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), IM_COL32(235, 150, 205, 255), 0, 0, t);
    else if (a == A_TRIANGLE)
        d->AddTriangle(ImVec2(c.x, c.y - r), ImVec2(c.x + r * 1.1f, c.y + r * 0.9f), ImVec2(c.x - r * 1.1f, c.y + r * 0.9f), IM_COL32(110, 215, 175, 255), t);
}

static std::string bind_text(const Binding &b) {
    static const char *btn[] = {"A", "B", "X", "Y", "Back", "Guía", "Start", "Palanca izq.", "Palanca der.", "LB", "RB",
                                "Cruceta arriba", "Cruceta abajo", "Cruceta izquierda", "Cruceta derecha"};
    static const char *axis[][2] = {{"Palanca izq. izquierda", "Palanca izq. derecha"}, {"Palanca izq. arriba", "Palanca izq. abajo"},
                                    {"Palanca der. izquierda", "Palanca der. derecha"}, {"Palanca der. arriba", "Palanca der. abajo"},
                                    {"LT", "LT"}, {"RT", "RT"}};
    static const struct { int sc; const char *name; } keys[] = {
        {SDL_SCANCODE_RETURN, "Enter"}, {SDL_SCANCODE_SPACE, "Espacio"}, {SDL_SCANCODE_UP, "Flecha arriba"},
        {SDL_SCANCODE_DOWN, "Flecha abajo"}, {SDL_SCANCODE_LEFT, "Flecha izquierda"}, {SDL_SCANCODE_RIGHT, "Flecha derecha"},
        {SDL_SCANCODE_BACKSPACE, "Retroceso"}, {SDL_SCANCODE_LSHIFT, "Mayús izq."}, {SDL_SCANCODE_RSHIFT, "Mayús der."},
        {SDL_SCANCODE_LCTRL, "Ctrl izq."}, {SDL_SCANCODE_RCTRL, "Ctrl der."}, {SDL_SCANCODE_CAPSLOCK, "Bloq Mayús"}};
    if (b.kind == B_KEY)
        for (auto &k : keys)
            if (k.sc == b.code) return k.name;
    if (b.kind == B_KEY) return SDL_GetKeyName(SDL_GetKeyFromScancode((SDL_Scancode)b.code));  // as printed on this keyboard
    if (b.kind == B_PAD_BUTTON && b.code >= 0 && b.code < (int)IM_ARRAYSIZE(btn)) return btn[b.code];
    if (b.kind == B_PAD_AXIS && b.code >= 0 && b.code < (int)IM_ARRAYSIZE(axis)) return axis[b.code][b.dir > 0];
    return binding_label(b);
}
static std::string binds_text(int a, bool pad) {
    std::string s;
    for (auto &b : g_input.binds[a])
        if ((b.kind != B_KEY) == pad) s += (s.empty() ? "" : "  /  ") + bind_text(b);
    return s;
}

static void set_binding(int action, const Binding &b) {
    bool pad = b.kind != B_KEY;
    std::string stolen;
    for (int a = 0; a < A_COUNT; a++) {
        auto &v = g_input.binds[a];
        size_t n = v.size();
        v.erase(std::remove_if(v.begin(), v.end(), [&](const Binding &o) {
            if (a == action) return (o.kind != B_KEY) == pad;
            return o.kind == b.kind && o.code == b.code && o.dir == b.dir && (o.device == b.device || o.device == "*" || b.device == "*");
        }), v.end());
        if (a != action && v.size() != n) stolen = row_name(a);
    }
    g_input.binds[action].push_back(b);
    input_save();
    if (!stolen.empty()) toast(bind_text(b) + " ya no controla " + stolen + ": ahora es " + row_name(action) + ".");
}

static void page_controls() {
    heading("Dispositivo");
    std::string label = "Teclado y cualquier mando";
    if (g_input.active_device == "keyboard") label = "Solo teclado";
    bool known = g_input.active_device == "any" || g_input.active_device == "keyboard";
    for (auto &d : g_devices)
        if (d.guid == g_input.active_device) label = "Solo " + d.name, known = true;
    if (!known) label = "Mando desconectado";
    std::string n = g_devices.empty() ? "No hay mandos conectados." : g_devices.size() == 1 ? "Conectado: " + g_devices[0].name : std::to_string(g_devices.size()) + " mandos conectados.";
    row("Jugar con", n.c_str());
    if (ImGui::BeginCombo("##dev", label.c_str())) {
        auto item = [&](const char *t, const std::string &id) {
            if (ImGui::Selectable((std::string(t) + "##" + id).c_str(), g_input.active_device == id)) {
                g_input.active_device = id;
                input_save();
            }
        };
        item("Teclado y cualquier mando", "any");
        item("Solo teclado", "keyboard");
        for (auto &d : g_devices) item(("Solo " + d.name).c_str(), d.guid);
        ImGui::EndCombo();
    }
    row_end();

    heading("Botones");
    small_text("Clic (o A en el mando) para cambiar. Al apretar un botón se ilumina su fila. En Konquest se camina con la palanca.");
    static const uint32_t bits[] = {0x10, 0x40, 0x80, 0x20, 0x4000, 0x2000, 0x8000, 0x1000, 0x100, 0x200, 0x8, 0x1};
    uint32_t mask = input_poll();
    uint8_t sx, sy;
    input_stick(&sx, &sy);
    if (ImGui::BeginTable("b", 3, ImGuiTableFlags_PadOuterX)) {
        ImGui::TableSetupColumn("PSP", 0, 1.f);
        ImGui::TableSetupColumn("Teclado", 0, 1.f);
        ImGui::TableSetupColumn("Mando", 0, 1.35f);
        ImGui::PushFont(f_small);
        ImGui::PushStyleColor(ImGuiCol_Text, k_muted);
        ImGui::PushStyleColor(ImGuiCol_TableHeaderBg, ImVec4(0, 0, 0, 0));
        ImGui::TableHeadersRow();
        ImGui::PopStyleColor(2);
        ImGui::PopFont();
        for (auto &r : k_rows) {
            bool on = r.a < A_STICK_UP ? (mask & bits[r.a]) != 0
                      : r.a == A_STICK_UP ? sy < 90 : r.a == A_STICK_DOWN ? sy > 166 : r.a == A_STICK_LEFT ? sx < 90 : sx > 166;
            ImGui::PushID(r.a);
            ImGui::TableNextRow();
            if (on) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, IM_COL32(242, 178, 71, 90));
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            if (r.a >= A_CROSS && r.a <= A_TRIANGLE) {
                ImVec2 p = ImGui::GetCursorScreenPos();
                symbol(r.a, ImVec2(p.x + 9 * ui, p.y + ImGui::GetFrameHeight() / 2), 6 * ui);
            }
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 28 * ui);
            ImGui::TextUnformatted(r.name);
            for (int pad = 0; pad < 2; pad++) {
                ImGui::TableNextColumn();
                std::string t = binds_text(r.a, pad != 0);
                bool none = t.empty();
                if (none) t = "Sin asignar";
                if (none) ImGui::PushStyleColor(ImGuiCol_Text, k_warn);
                if (ImGui::Button((t + (pad ? "##p" : "##k")).c_str(), ImVec2(-1, 0))) {
                    if (pad && g_devices.empty()) toast("Conecta un mando para cambiar sus botones.", true);
                    else {
                        g_cap_action = r.a;
                        g_cap_pad = pad != 0;
                        g_cap_armed = false;
                    }
                }
                if (none) ImGui::PopStyleColor();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    heading("Ajuste fino");
    int dz = (g_input.axis_deadzone * 100 + 16383) / 32767;
    row("Zona muerta de la palanca", "Súbela si el personaje se mueve solo.");
    if (ImGui::SliderInt("##dz", &dz, 6, 90, "%d%%", ImGuiSliderFlags_AlwaysClamp)) g_input.axis_deadzone = dz * 32767 / 100;
    if (ImGui::IsItemDeactivatedAfterEdit()) input_save();
    row_end();
    static const char *lr[] = {"Gana la última", "Ninguna", "Gana la primera"};
    static const char *ud[] = {"Gana la última", "Ninguna", "Gana la primera", "Gana arriba", "Las dos"};
    int v = g_input.socd_lr;
    if (v > 2) v = 0;
    if (row_combo("Izquierda + derecha a la vez", "Para teclado y mandos tipo hitbox.", &v, lr, 3)) g_input.socd_lr = (Socd)v, input_save();
    v = g_input.socd_ud;
    if (row_combo("Arriba + abajo a la vez", nullptr, &v, ud, 5)) g_input.socd_ud = (Socd)v, input_save();
    if (ImGui::Button("Controles por defecto")) {
        input_defaults();
        input_save();
        toast("Controles por defecto restaurados");
    }
}

static std::string backup_label(const std::string &name) {  // folder "2026-12-23_00-59-08"
    int Y, M, D, h, m, s;
    if (sscanf(name.c_str(), "%d-%d-%d_%d-%d-%d", &Y, &M, &D, &h, &m, &s) != 6) return name;
    char t[96];
    snprintf(t, sizeof t, "%02d-%02d-%04d  %02d:%02d:%02d", D, M, Y, h, m, s);
    return t;
}

static void page_saves() {
    heading("Tus partidas");
    if (g_saves.empty()) small_text("Todavía no hay partidas. El juego guarda solo al volver al menú principal.");
    for (auto &s : g_saves) {
        ImGui::TextUnformatted(when_text((long long)s.when, "Guardada el %d-%m-%Y a las %H:%M").c_str());
        ImGui::SameLine();
        ImGui::TextColored(k_muted, "%s  ·  %llu KB", s.folder.c_str(), (unsigned long long)(s.bytes + 1023) / 1024);
    }
    ImGui::BeginDisabled(g_saves.empty());
    if (ImGui::Button("Hacer respaldo")) {
        std::string e = game_running() ? "Cierra el juego antes de hacer un respaldo." : make_backup(g_savedata, g_backups);
        refresh_saves();
        toast(e.empty() ? "Respaldo creado" : e, !e.empty());
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Abrir carpeta")) open_path(g_savedata);

    heading("Respaldos");
    if (g_baks.empty()) small_text("Un respaldo es una copia de todas tus partidas. Haz uno antes de probar algo arriesgado.");
    for (auto &b : g_baks) {
        ImGui::PushID(b.name.c_str());
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(backup_label(b.name).c_str());
        if (b.name.find("_auto") != std::string::npos) {
            ImGui::SameLine();
            ImGui::TextColored(k_muted, "automático, antes de restaurar");
        }
        ImGui::SameLine(ImGui::GetContentRegionMax().x - 120 * ui);
        if (ImGui::Button("Restaurar", ImVec2(120 * ui, 0))) g_restore = b.name;
        ImGui::PopID();
    }
    if (!g_baks.empty() && ImGui::Button("Abrir carpeta de respaldos")) open_path(g_backups);
}

static void page_textures() {
    heading("Paquetes de texturas");
    static Uint32 next;
    static int count;
    static bool ini;
    if (SDL_GetTicks() >= next) {  // the player copies files with this page open
        next = SDL_GetTicks() + 2000;
        std::error_code ec;
        count = 0;
        ini = fs::exists(g_textures / "textures.ini", ec);
        for (const auto &e : fs::directory_iterator(g_textures, ec)) count += e.path().extension() == ".png";
    }
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted("Sirven los paquetes en formato de PPSSPP para ULUS10102. Copia su contenido (textures.ini y los PNG) en la carpeta de texturas.");
    ImGui::PopTextWrapPos();
    if (ini || count) ImGui::TextColored(k_ok, "Encontrado: %s%d PNG en la carpeta principal", ini ? "textures.ini y " : "", count);
    else ImGui::TextColored(k_muted, "No hay ningún paquete instalado.");
    if (ImGui::Button("Abrir carpeta de texturas")) open_path(g_textures);
    ImGui::Dummy(ImVec2(0, 4 * ui));
    small_text("Para crear el tuyo: en el juego, F1 > Textures > Dump new textures guarda las originales en la subcarpeta new.");
}

static void page_game() {
    heading("Disco");
    if (g_disc.ok) ImGui::TextColored(k_ok, "%s  ·  %s v%s  ·  verificado", g_disc.title.c_str(), g_disc.id.c_str(), g_disc.version.c_str());
    else {
        ImGui::PushStyleColor(ImGuiCol_Text, k_warn);
        ImGui::TextWrapped("%s", g_disc.error.c_str());
        ImGui::PopStyleColor();
    }
    if (!g_state.iso.empty()) small_text(g_state.iso.c_str());
    if (ImGui::Button("Elegir otro ISO...")) pick_iso();

    heading("Acceso directo");
    if (ImGui::Button("Crear en el escritorio")) {
        wchar_t *d = nullptr;
        std::string e = "no encuentro el escritorio";
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &d))) e = make_shortcut(d);
        CoTaskMemFree(d);
        toast(e.empty() ? "Acceso directo creado en el escritorio" : "No se pudo crear: " + e, !e.empty());
    }

    heading("Si algo falla");
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted("El juego anota lo que hace en un registro. Si se cierra solo o se ve mal, ese archivo ayuda a encontrar la causa.");
    ImGui::PopTextWrapPos();
    std::error_code ec;
    ImGui::BeginDisabled(!fs::exists(g_run / "jugar.log", ec));
    if (ImGui::Button("Ver registro")) open_path(g_run / "jugar.log");
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Abrir carpeta del juego")) open_path(g_run);
}

// ---------------------------------------------------------------- popups

static bool begin_modal(const char *title, float w) {
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(w * ui, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(26 * ui, 22 * ui));
    bool r = ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar();
    return r;
}

static void popups() {
    if (g_cap_action >= 0 && !ImGui::IsPopupOpen("captura")) ImGui::OpenPopup("captura");
    if (begin_modal("captura", 460)) {
        ImGui::PushFont(f_head);
        ImGui::Text("%s", g_cap_action >= 0 ? row_name(g_cap_action) : "");
        ImGui::PopFont();
        ImGui::TextUnformatted(g_cap_pad ? "Aprieta un botón o mueve una palanca del mando." : "Aprieta una tecla.");
        small_text("Esc cancela.");
        Binding b;
        bool pressed = input_capture(&b);
        if (SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_ESCAPE]) g_cap_action = -1;
        else if (!g_cap_armed) g_cap_armed = !pressed;
        else if (pressed && (b.kind != B_KEY) == g_cap_pad) {
            int c = b.code;
            if (b.kind == B_KEY && (c == SDL_SCANCODE_F || c == SDL_SCANCODE_F1 || c == SDL_SCANCODE_F2 || c == SDL_SCANCODE_F11))
                toast(bind_text(b) + " está reservada: el juego la usa para la ventana y los ajustes.", true), g_cap_armed = false;
            else {
                set_binding(g_cap_action, b);
                g_cap_action = -1;
            }
        }
        if (g_cap_action < 0) {
            g_mute_input = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (!g_restore.empty() && !ImGui::IsPopupOpen("restaurar")) ImGui::OpenPopup("restaurar");
    if (begin_modal("restaurar", 520)) {
        ImGui::PushFont(f_head);
        ImGui::TextUnformatted("¿Restaurar este respaldo?");
        ImGui::PopFont();
        ImGui::TextWrapped("Reemplaza tus partidas actuales por las del respaldo %s.%s", backup_label(g_restore).c_str(),
                           g_saves.empty() ? "" : " Antes se guarda un respaldo automático de las actuales.");
        ImGui::Dummy(ImVec2(0, 4 * ui));
        bool done = false;
        if (gold_button("Restaurar", ImVec2(150 * ui, 0), f_body)) {
            std::string e = game_running() ? "Cierra el juego antes de restaurar." : restore_backup(g_backups / from_utf8(g_restore), g_savedata, g_backups);
            refresh_saves();
            toast(e.empty() ? "Partidas restauradas" : e, !e.empty());
            done = true;
        }
        ImGui::SameLine();
        done |= ImGui::Button("Cancelar", ImVec2(150 * ui, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false);
        ImGui::SetItemDefaultFocus();
        if (done) {
            g_restore.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (g_open_crash) ImGui::OpenPopup("fallo"), g_open_crash = false;
    if (begin_modal("fallo", 760)) {
        ImGui::PushFont(f_head);
        ImGui::TextUnformatted(g_crash_title);
        ImGui::PopFont();
        ImGui::TextWrapped("%s", g_crash_help);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0.45f));
        if (ImGui::BeginChild("d", ImVec2(0, 230 * ui), ImGuiChildFlags_AlwaysUseWindowPadding)) small_text(g_crash.c_str());
        ImGui::EndChild();
        ImGui::PopStyleColor();
        if (ImGui::Button("Copiar detalle")) SDL_SetClipboardText(g_crash.c_str()), toast("Detalle copiado");
        ImGui::SameLine();
        if (ImGui::Button("Ver registro")) open_path(g_crash_log);
        ImGui::SameLine();
        if (gold_button("Cerrar", ImVec2(120 * ui, 0), f_body) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
        ImGui::SetItemDefaultFocus();
        ImGui::EndPopup();
    }
}

// ---------------------------------------------------------------- frame

static void draw() {
    ImGuiViewport *vp = ImGui::GetMainViewport();
    ImVec2 S = vp->Size;
    ImDrawList *bg = ImGui::GetBackgroundDrawList();
    bg->AddRectFilled(ImVec2(0, 0), S, IM_COL32(8, 14, 14, 255));
    if (g_backdrop.id) {  // cover the window, keeping the temple on the right
        float ia = (float)g_backdrop.w / g_backdrop.h, wa = S.x / S.y;
        ImVec2 a(0, 0), b(1, 1);
        if (wa < ia) a.x = 1 - wa / ia;
        else a.y = (1 - ia / wa) / 2, b.y = 1 - a.y;
        bg->AddImage((ImTextureID)(intptr_t)g_backdrop.id, ImVec2(0, 0), S, a, b);
        bg->AddRectFilledMultiColor(ImVec2(0, 0), S, IM_COL32(3, 7, 7, 190), IM_COL32(3, 7, 7, 20), IM_COL32(3, 7, 7, 90), IM_COL32(3, 7, 7, 215));
    }
    const ImGuiWindowFlags fixed = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus;
    float rail = 232 * ui;

    bg->AddRectFilled(ImVec2(0, 0), ImVec2(rail, S.y), k_rail);
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(rail, S.y));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14 * ui, 22 * ui));
    ImGui::Begin("rail", nullptr, fixed);
    ImGui::PopStyleVar();
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 4 * ui));
    for (int i = 0; i < P_COUNT; i++) {
        bool sel = g_page == i;
        ImGui::PushStyleColor(ImGuiCol_Button, sel ? ImVec4(0.95f, 0.70f, 0.28f, 0.17f) : ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_Text, sel ? k_gold : k_text);
        if (ImGui::Button(k_pages[i], ImVec2(-1, 42 * ui))) g_page = i;
        ImGui::PopStyleColor(2);
    }
    ImGui::PopStyleVar(2);
    if (!g_devices.empty()) small_text("Mando: LB / RB cambian de sección, Start juega.");
    if (g_page != P_HOME && !g_inst && missing().empty()) {
        ImGui::SetCursorPosY(S.y - 70 * ui);
        if (gold_button("JUGAR", ImVec2(-1, 48 * ui), f_head)) play();
    }
    ImGui::End();

    float m = 30 * ui;
    ImVec2 p0(rail + m, m), sz(S.x - rail - 2 * m, S.y - 2 * m);
    if (g_page != P_HOME) {
        sz.x = std::min(sz.x, 900 * ui);
        bg->AddRectFilled(p0, ImVec2(p0.x + sz.x, p0.y + sz.y), k_surface, 6 * ui);
    }
    ImGui::SetNextWindowPos(p0);
    ImGui::SetNextWindowSize(sz);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, g_page == P_HOME ? ImVec2(10 * ui, 0) : ImVec2(28 * ui, 22 * ui));
    char id[16];
    snprintf(id, sizeof id, "page%d", g_page);  // each page keeps its own scroll
    ImGui::Begin(id, nullptr, (fixed & ~ImGuiWindowFlags_NoScrollbar) | (g_page == P_HOME ? ImGuiWindowFlags_NoScrollbar : 0));
    ImGui::PopStyleVar();
    static void (*const pages[P_COUNT])() = {page_home, page_video, page_controls, page_saves, page_textures, page_game};
    pages[g_page]();
    popups();
    ImGui::End();

    if (!g_toast.empty() && SDL_GetTicks() < g_toast_until) {
        ImDrawList *d = ImGui::GetForegroundDrawList();
        float wrap = std::min(560 * ui, S.x - rail - 80 * ui);
        ImVec2 ts = f_body->CalcTextSizeA(f_body->FontSize, FLT_MAX, wrap, g_toast.c_str());
        ImVec2 q(S.x - ts.x - 60 * ui, S.y - ts.y - 48 * ui);
        ImVec2 r(q.x + ts.x + 36 * ui, q.y + ts.y + 24 * ui);
        d->AddRectFilled(q, r, IM_COL32(14, 21, 21, 250), 5 * ui);
        d->AddRect(q, r, ImGui::GetColorU32(g_toast_bad ? k_warn : k_gold), 5 * ui);
        d->AddText(f_body, f_body->FontSize, ImVec2(q.x + 18 * ui, q.y + 12 * ui), ImGui::GetColorU32(k_text), g_toast.c_str(), nullptr, wrap);
    }
}

static bool anything_pressed() {
    Binding b;
    return input_capture(&b) || SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_ESCAPE];
}

static void frame() {
    SDL_Event e;
    int left = SDL_WaitEventTimeout(&e, g_game ? 200 : 16);
    ImGuiIO &io = ImGui::GetIO();
    if (g_mute_input && !anything_pressed()) g_mute_input = false;
    bool quiet = g_mute_input || g_cap_action >= 0 || g_game;
    for (; left; left = SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) g_quit = true;
        if (e.type == SDL_JOYDEVICEADDED) input_device_added(e.jdevice.which);
        if (e.type == SDL_JOYDEVICEREMOVED) input_device_removed(e.jdevice.which);
        if (g_game || (quiet && e.type == SDL_KEYDOWN)) continue;
        ImGui_ImplSDL2_ProcessEvent(&e);
        if (quiet || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)) continue;
        if (e.type == SDL_CONTROLLERBUTTONDOWN) {
            if (e.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER) g_page = (g_page + P_COUNT - 1) % P_COUNT;
            if (e.cbutton.button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) g_page = (g_page + 1) % P_COUNT;
            if (e.cbutton.button == SDL_CONTROLLER_BUTTON_START) play();
        }
    }
    if (g_game) {
        if (WaitForSingleObject(g_game, 0) == WAIT_OBJECT_0) game_ended();
        return;
    }
    if (g_inst) install_poll();
    if (g_mute_input || g_cap_action >= 0) io.ConfigFlags &= ~(ImGuiConfigFlags_NavEnableGamepad | ImGuiConfigFlags_NavEnableKeyboard);
    else io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad | ImGuiConfigFlags_NavEnableKeyboard;
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();
    draw();
    ImGui::Render();
    int w, h;
    SDL_GL_GetDrawableSize(g_win, &w, &h);
    glViewport(0, 0, w, h);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

// Without a window, for RecompLauncher (recomplauncher.json):
//   --prepare --game=<iso>   builds the game; prints "progress <0-1> <text>", or "wrong-input game <reason>"
//   --play --game=<iso>      runs it until it closes and returns its exit code
static int run_cli(bool prepare, const std::wstring &iso) {
    auto say = [](const std::string &s) { printf("%s\n", s.c_str()), fflush(stdout); };
    if (!iso.empty() && to_utf8(iso) != g_state.iso) g_state.iso = to_utf8(iso), remember();
    g_disc = probe_disc(from_utf8(g_state.iso));
    if (!g_disc.ok) {
        std::string found = g_disc.id.empty() ? "" : " This one is " + g_disc.id + " v" + g_disc.version + ".";
        say("wrong-input game It has to be an unmodified .iso of Mortal Kombat: Unchained, USA, ULUS-10102 v1.03." + found);
        return 2;
    }
    if (prepare) {
        std::error_code ec;
        settings_load(&g_set, SETTINGS_FILE);
        if (fs::exists(SETTINGS_FILE, ec)) settings_save(&g_set, SETTINGS_FILE);  // v0.1.0's single line, which it cannot edit
        if (g_installed) return say("progress 1 Already built"), 0;
        install();
        if (!g_inst) return say(g_toast), 1;
        for (int last = -1; g_inst; Sleep(100)) {
            install_poll();
            if (g_inst && g_inst_pct != last) {
                char line[64];
                snprintf(line, sizeof line, "progress %.2f Building the game", (last = g_inst_pct) / 100.);
                say(line);
            }
        }
        if (!g_installed) return say(g_crash), 1;
        return say("progress 1 Ready to play"), 0;
    }
    play();
    if (!g_game) return say(g_toast), 1;
    WaitForSingleObject(g_game, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(g_game, &code);
    game_ended();
    if (code) say(g_crash);
    return (int)code;
}

static bool find_repo() {
    wchar_t self[2048];
    GetModuleFileNameW(nullptr, self, 2048);
    std::error_code ec;
    g_repo = fs::path(self).parent_path();
    if ((g_packaged = fs::exists(g_repo / "motor/instalar.py", ec))) return true;
    for (fs::path p = fs::path(self).parent_path(); p.has_relative_path(); p = p.parent_path())
        if (fs::exists(p / "launcher" / "core.h", ec)) {
            g_repo = p;
            return true;
        }
    return false;
}

int main(int argc, char **argv) {
    if (!find_repo()) {
        MessageBoxW(nullptr, L"Faltan archivos al lado de MK Unchained.exe. Descomprime el ZIP completo y ábrelo desde esa carpeta.\n"
                             L"Para abrirlo desde otro lugar, usa un acceso directo.", L"MK Unchained", MB_ICONERROR);
        return 1;
    }
    // --acceso <folder>: only create the shortcut there
    if (argc > 2 && !strcmp(argv[1], "--acceso")) return make_shortcut(fs::path(argv[2])).empty() ? 0 : 1;
    const char *shot = getenv("LAUNCHER_SHOT");  // "page:file.png[:WxH]": draw that page without a window and leave
    int wargc = 0;
    wchar_t **wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);  // argv cannot hold every path
    bool prepare = argc > 1 && !strcmp(argv[1], "--prepare"), cli = prepare || (argc > 1 && !strcmp(argv[1], "--play"));
    std::wstring cli_iso = cli && wargc > 2 && !wcsncmp(wargv[2], L"--game=", 7) ? wargv[2] + 7 : L"";
    if (!shot && !cli) {  // a second launcher brings the first one forward
        CreateMutexW(nullptr, FALSE, L"Local\\mku-recomp-launcher");
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            HWND w = FindWindowW(L"SDL_app", L"Mortal Kombat: Unchained");
            if (w && IsWindowVisible(w)) {
                ShowWindow(w, SW_RESTORE);
                SetForegroundWindow(w);
            }
            return 0;
        }
    }
    g_run = getenv("LAUNCHER_RUN") ? fs::path(getenv("LAUNCHER_RUN")) : g_repo / (g_packaged ? "datos" : "run");  // tests use another folder
    g_exe = g_repo / (g_packaged ? "juego/mku.exe" : "build/native/mku.exe");
    g_image = g_repo / (g_packaged ? "juego/image.bin" : "build/gen/image.bin");
    g_exe.make_preferred();
    g_image.make_preferred();
    g_savedata = g_run / "ms0" / "PSP" / "SAVEDATA";
    g_backups = g_run / "respaldos";
    g_textures = g_run / "textures" / "ULUS10102";
    std::error_code ec;
    fs::create_directories(g_run / "ms0", ec);
    fs::current_path(g_run, ec);  // like the game: settings live in ms0/ of the current folder
    if (ec) {
        MessageBoxW(nullptr, (L"No se puede usar la carpeta " + g_run.wstring()).c_str(), L"MK Unchained", MB_ICONERROR);
        return 1;
    }

    if (cli) {
        load_state("launcher.cfg", g_state);
        check_installed();
        return run_cli(prepare, cli_iso);
    }

    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
    SDL_SetHint(SDL_HINT_APP_NAME, "MK Unchained");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER)) {
        MessageBoxA(nullptr, SDL_GetError(), "MK Unchained", MB_ICONERROR);
        return 1;
    }
    float dpi = 96;
    if (!SDL_GetDisplayDPI(0, nullptr, &dpi, nullptr) && dpi > 0) ui = std::max(1.f, dpi / 96.f);
    int W = (int)(1120 * ui), H = (int)(680 * ui), page = 0;
    char file[512] = "";
    if (shot) {
        ui = getenv("LAUNCHER_SCALE") ? (float)atof(getenv("LAUNCHER_SCALE")) : 1.f;
        W = 1120, H = 680;
        sscanf(shot, "%d,%511[^,],%dx%d", &page, file, &W, &H);
        g_page = std::max(0, std::min(page, P_COUNT - 1));
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    g_win = SDL_CreateWindow("Mortal Kombat: Unchained", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W, H,
                             SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (shot ? SDL_WINDOW_HIDDEN : 0));
    SDL_GLContext gl = g_win ? SDL_GL_CreateContext(g_win) : nullptr;
    if (!gl) {
        MessageBoxW(nullptr, L"El launcher necesita OpenGL 3.3. Actualiza el controlador de tu tarjeta gráfica.", L"MK Unchained", MB_ICONERROR);
        return 1;
    }
    SDL_SetWindowMinimumSize(g_win, (int)(860 * ui), (int)(540 * ui));
    SDL_GL_SetSwapInterval(1);
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    apply_style();
    f_body = font("bahnschrift.ttf", 17);
    f_small = font("bahnschrift.ttf", 14.5f);
    f_head = font("bahnschrift.ttf", 23);
    f_big = font("bahnschrift.ttf", 32);
    ImGui_ImplSDL2_InitForOpenGL(g_win, gl);
    ImGui_ImplOpenGL3_Init("#version 330 core");

    load_state("launcher.cfg", g_state);
    if (g_state.iso.empty())
        for (const fs::path &dir : {g_repo.parent_path() / "game", g_repo / "game", g_repo})
            for (const auto &e : fs::directory_iterator(dir, ec))
                if (g_state.iso.empty() && !_wcsicmp(e.path().extension().c_str(), L".iso")) g_state.iso = to_utf8(e.path().wstring());
    settings_load(&g_set, SETTINGS_FILE);
    input_load();
    refresh_saves();
    load_disc();
    if (g_packaged) check_installed();

    if (shot) {
        for (int i = 0; i < 8; i++) frame();
        std::vector<uint8_t> px((size_t)W * H * 3);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadBuffer(GL_BACK);
        glReadPixels(0, 0, W, H, GL_RGB, GL_UNSIGNED_BYTE, px.data());
        stbi_flip_vertically_on_write(1);
        return stbi_write_png(file, W, H, 3, px.data(), W * 3) ? 0 : 1;
    }
    while (!g_quit || g_game) {  // closing it while the game runs waits, so the time played is kept
        frame();
        if (!g_game) SDL_GL_SwapWindow(g_win);
    }
    if (g_inst) install_cancel();
    return 0;
}
