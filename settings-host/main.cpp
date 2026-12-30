/*
 * Latch Settings Host
 *
 * Opens a native Win32 window hosting a WebView2 browser that renders
 * the React settings UI from settings-ui/dist/index.html.
 *
 * Bridges JS -> C for: get/set layout, get calibration, trigger
 * calibration, get/set enabled state.
 *
 * The C core (latch.exe) watches latch_layout.cfg for changes, so our
 * only responsibility here is reading/writing that file. We don't talk
 * to latch.exe directly; the file is the IPC.
 */

#include "webview.h"

#include <windows.h>
#include <shlwapi.h>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>
#include <sys/stat.h>
#include <shlobj.h>
#include <ctime>

#pragma comment(lib, "shlwapi.lib")

static const char* CELL_KEYS[9] = {
    "TL","T","TR","L","C","R","BL","B","BR"
};

/* Preset actions - keep in sync with src/actions.c. */
struct ActionMeta { const char* key; const char* name; const char* group; };
static const ActionMeta PRESETS[] = {
    { "none",             "(empty)",       "None"      },
    { "media_play_pause", "Play / Pause",  "Media"     },
    { "media_next",       "Next track",    "Media"     },
    { "media_prev",       "Prev track",    "Media"     },
    { "media_stop",       "Stop",          "Media"     },
    { "volume_up",        "Volume +",      "Audio"     },
    { "volume_down",      "Volume -",      "Audio"     },
    { "volume_mute",      "Mute",          "Audio"     },
    { "brightness_up",    "Brightness +",  "Display"   },
    { "brightness_down",  "Brightness -",  "Display"   },
    { "task_view",        "Task View",     "Window"    },
    { "show_desktop",     "Show Desktop",  "Window"    },
    { "desktop_left",     "Desktop Left",  "Window"    },
    { "desktop_right",    "Desktop Right", "Window"    },
    { "copy",             "Copy",          "Clipboard" },
    { "paste",            "Paste",         "Clipboard" },
    { "cut",              "Cut",           "Clipboard" },
};
static const int PRESET_COUNT = sizeof(PRESETS)/sizeof(PRESETS[0]);

/* --- paths --- */

static std::string g_exe_dir;
static std::string g_core_dir;

static std::string path_join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    char last = a.back();
    if (last == '\\' || last == '/') return a + b;
    return a + "\\" + b;
}

static std::string exe_dir() {
    char buf[MAX_PATH];
    GetModuleFileNameA(nullptr, buf, MAX_PATH);
    PathRemoveFileSpecA(buf);
    return std::string(buf);
}

static std::string layout_path()   { return path_join(g_core_dir, "latch_layout.cfg"); }
static std::string calib_path()    { return path_join(g_core_dir, "latch_calibration.cfg"); }
static std::string enabled_path()  { return path_join(g_core_dir, "latch_enabled.cfg"); }
static std::string calib_trigger() { return path_join(g_core_dir, "latch_calibrate.trigger"); }
static std::string calib_state()   { return path_join(g_core_dir, "latch_calib_state.cfg"); }
static std::string heartbeat()     { return path_join(g_core_dir, "latch_heartbeat.cfg"); }

/* --- tiny JSON helpers --- */

static std::string json_escape(const std::string& s) {
    std::string o; o.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
            case '"':  o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n";  break;
            case '\r': o += "\\r";  break;
            case '\t': o += "\\t";  break;
            default:
                if ((unsigned char)c < 0x20) { char b[8]; sprintf_s(b,8,"\\u%04x",c); o += b; }
                else o += c;
        }
    }
    return o;
}

/* Extract the index-th string from a JSON array (webview bind args). */
static std::string get_str_arg(const std::string& req, int index) {
    int depth = 0;
    int cur_idx = -1;
    bool in_str = false;
    std::string buf;
    for (size_t i = 0; i < req.size(); ++i) {
        char c = req[i];
        if (!in_str) {
            if (c == '[')      { depth++; if (depth == 1) cur_idx = 0; }
            else if (c == ']') { depth--; }
            else if (c == ',' && depth == 1) { cur_idx++; }
            else if (c == '"' && depth == 1) {
                if (cur_idx == index) {
                    in_str = true;
                } else {
                    ++i;
                    while (i < req.size() && req[i] != '"') {
                        if (req[i] == '\\' && i+1 < req.size()) ++i;
                        ++i;
                    }
                }
            }
        } else {
            if (c == '\\' && i+1 < req.size()) { buf += req[i+1]; ++i; }
            else if (c == '"') return buf;
            else buf += c;
        }
    }
    return "";
}

/* --- config file read/write --- */

static std::vector<std::string> load_layout() {
    std::vector<std::string> cells = {
        "media_prev","media_play_pause","media_next",
        "volume_down","volume_mute","volume_up",
        "brightness_down","task_view","brightness_up"
    };
    std::ifstream f(layout_path());
    if (!f.is_open()) return cells;

    std::string line;
    while (std::getline(f, line)) {
        size_t a = line.find_first_not_of(" \t\r\n");
        if (a == std::string::npos) continue;
        if (line[a] == '#' || line[a] == ';') continue;
        size_t eq = line.find('=', a);
        if (eq == std::string::npos) continue;
        std::string k = line.substr(a, eq - a);
        std::string v = line.substr(eq + 1);
        auto trim = [](std::string& s) {
            size_t p = s.find_first_not_of(" \t\r\n"); if (p != std::string::npos) s = s.substr(p);
            size_t q = s.find_last_not_of(" \t\r\n");  if (q != std::string::npos) s = s.substr(0, q + 1);
            else s.clear();
        };
        trim(k); trim(v);
        for (int i = 0; i < 9; ++i) {
            if (_stricmp(CELL_KEYS[i], k.c_str()) == 0) { cells[i] = v; break; }
        }
    }
    return cells;
}

static bool save_layout(const std::vector<std::string>& cells) {
    std::ofstream f(layout_path());
    if (!f.is_open()) return false;
    f << "# Latch layout -- written by latch-settings.exe\n";
    f << "# Each line maps one of the 9 grid cells to an action.\n";
    f << "# Presets: media_play_pause, volume_up, brightness_up, task_view, etc.\n";
    f << "# Custom:  keys:ctrl+shift+s\n\n";
    for (int i = 0; i < 9 && i < (int)cells.size(); ++i) {
        f << CELL_KEYS[i] << " = " << cells[i] << "\n";
    }
    return true;
}

struct Calib { bool known; int mn_x, mx_x, mn_y, mx_y; };

static Calib load_calib() {
    Calib c = { false, 0, 0, 0, 0 };
    std::ifstream f(calib_path());
    if (!f.is_open()) return c;
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("min_x=", 0) == 0) c.mn_x = atoi(line.c_str() + 6);
        else if (line.rfind("max_x=", 0) == 0) c.mx_x = atoi(line.c_str() + 6);
        else if (line.rfind("min_y=", 0) == 0) c.mn_y = atoi(line.c_str() + 6);
        else if (line.rfind("max_y=", 0) == 0) c.mx_y = atoi(line.c_str() + 6);
    }
    if (c.mx_x > c.mn_x && c.mx_y > c.mn_y) c.known = true;
    return c;
}

static bool load_enabled() {
    std::ifstream f(enabled_path());
    if (!f.is_open()) return true;
    std::string s; std::getline(f, s);
    return !(s == "0" || s == "false" || s == "off");
}

static bool save_enabled(bool v) {
    std::ofstream f(enabled_path());
    if (!f.is_open()) return false;
    f << (v ? "1" : "0") << "\n";
    return true;
}

static bool request_calibration() {
    std::ofstream f(calib_trigger());
    if (!f.is_open()) return false;
    f << "1\n";
    return true;
}

/* --- JSON response builders --- */

static std::string json_layout() {
    auto cells = load_layout();
    std::ostringstream o;
    o << "{\"cells\":[";
    for (int i = 0; i < 9; ++i) {
        if (i) o << ",";
        o << "\"" << json_escape(cells[i]) << "\"";
    }
    o << "],\"actions\":[";
    for (int i = 0; i < PRESET_COUNT; ++i) {
        if (i) o << ",";
        o << "{\"key\":\"" << PRESETS[i].key
          << "\",\"name\":\"" << PRESETS[i].name
          << "\",\"group\":\"" << PRESETS[i].group << "\"}";
    }
    o << "]}";
    return o.str();
}

static std::string json_calibration() {
    Calib c = load_calib();
    std::ostringstream o;
    o << "{\"known\":" << (c.known ? "true" : "false")
      << ",\"min_x\":" << c.mn_x
      << ",\"max_x\":" << c.mx_x
      << ",\"min_y\":" << c.mn_y
      << ",\"max_y\":" << c.mx_y << "}";
    return o.str();
}

/* --- webview binding callbacks --- */

static std::string cb_get_layout(const std::string&) { return json_layout(); }

static std::string cb_set_layout(const std::string& req) {
    std::vector<std::string> cells(9);
    size_t inner = req.find('[', 1);
    if (inner == std::string::npos) return "{\"error\":\"bad args\"}";
    std::string inner_str = req.substr(inner);
    for (int i = 0; i < 9; ++i) cells[i] = get_str_arg(inner_str, i);
    if (!save_layout(cells)) return "{\"error\":\"could not write\"}";
    return "{}";
}

static std::string cb_get_calibration(const std::string&) { return json_calibration(); }

static std::string cb_start_calibration(const std::string&) {
    /* Reset the state file so the UI's first poll doesn't see stale
       step=4/corner=done from a previous calibration run. */
    FILE* f = fopen(calib_state().c_str(), "w");
    if (f) { fputs("step=-1\ncorner=starting\n", f); fclose(f); }
    if (!request_calibration()) return "{\"error\":\"could not write trigger\"}";
    return "{}";
}



static std::string cb_is_core_running(const std::string&) {
    struct _stat64 st;
    if (_stat64(heartbeat().c_str(), &st) != 0) return "false";
    time_t now = time(nullptr);
    return (now - st.st_mtime <= 3) ? "true" : "false";
}

static std::string cb_get_calib_step(const std::string&) {
    std::ifstream f(calib_state());
    if (!f.is_open()) return "{\"index\":-1,\"total\":4,\"corner\":\"idle\"}";
    int step = -1;
    std::string corner = "idle";
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("step=", 0) == 0) step = atoi(line.c_str() + 5);
        else if (line.rfind("corner=", 0) == 0) corner = line.substr(7);
    }
    while (!corner.empty() && (corner.back() == '\r' || corner.back() == '\n'))
        corner.pop_back();
    std::ostringstream o;
    o << "{\"index\":" << step << ",\"total\":4,\"corner\":\"" << corner << "\"}";
    return o.str();
}

static std::string cb_is_enabled(const std::string&) { return load_enabled() ? "true" : "false"; }

static std::string cb_set_enabled(const std::string& req) {
    bool v = req.find("true") != std::string::npos;
    save_enabled(v);
    return "{}";
}

/* --- entry point --- */

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    g_exe_dir  = exe_dir();

    /* All cfg files Latch writes at runtime live under
       %APPDATA%\Latch\, so the app works whether it's installed
       to Program Files (read-only for users) or run from a dev tree.
       Fall back to the exe dir if the folder lookup fails. */
    {
        char base[MAX_PATH] = "";
        if (SHGetFolderPathA(NULL, CSIDL_APPDATA, NULL, 0, base) == S_OK) {
            g_core_dir = std::string(base) + "\\Latch";
            CreateDirectoryA(g_core_dir.c_str(), nullptr);
        } else {
            g_core_dir = g_exe_dir;
        }
    }

    /* WebView2 by default blocks file:// pages from loading sibling
       file:// resources (CORS). Our Vite bundle is index.html plus
       assets/*.js and assets/*.css, which all live under file://, so
       we have to relax that. This env var must be set BEFORE the
       WebView2 controller is created. */
    SetEnvironmentVariableA(
        "WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS",
        "--disable-web-security --allow-file-access-from-files");

    try {
        webview::webview w(true, nullptr);
        w.set_title("Latch Settings");
        w.set_size(840, 760, WEBVIEW_HINT_NONE);

        w.bind("latchGetLayout",        cb_get_layout);
        w.bind("latchSetLayout",        cb_set_layout);
        w.bind("latchGetCalibration",   cb_get_calibration);
        w.bind("latchStartCalibration", cb_start_calibration);
        w.bind("latchGetCalibrationStep", cb_get_calib_step);
        w.bind("latchIsCoreRunning",      cb_is_core_running);
        w.bind("latchIsEnabled",        cb_is_enabled);
        w.bind("latchSetEnabled",       cb_set_enabled);

        /* Install window.latch shim so the React UI can call us. */
        w.init(R"(
            (function() {
                window.latch = {
                    getLayout:        () => window.latchGetLayout().then((r) => typeof r === 'string' ? JSON.parse(r) : r),
                    setLayout:        (cells) => window.latchSetLayout(cells).then(() => undefined),
                    getCalibration:   () => window.latchGetCalibration().then((r) => typeof r === 'string' ? JSON.parse(r) : r),
                    startCalibration: async (onProgress) => {
                        await window.latchStartCalibration();
                        /* Poll real calibration step from the core.
                           Only accept 'done' AFTER seeing at least one
                           in-progress state, so stale 'done' from a
                           previous run doesn't short-circuit the UI. */
                        let lastIdx = -2;
                        let sawInProgress = false;
                        for (let tries = 0; tries < 600; tries++) {
                            await new Promise(r => setTimeout(r, 200));
                            const raw = await window.latchGetCalibrationStep();
                            const step = typeof raw === 'string' ? JSON.parse(raw) : raw;
                            if (step.index !== lastIdx) {
                                onProgress && onProgress(step);
                                lastIdx = step.index;
                            }
                            if (step.corner !== 'done' && step.corner !== 'idle'
                                && step.corner !== 'starting') {
                                sawInProgress = true;
                            }
                            if (step.corner === 'done' && sawInProgress) break;
                        }
                        return await window.latch.getCalibration();
                    },
                    isEnabled:     () => window.latchIsEnabled().then((v) => v === true || v === 'true'),
                    isCoreRunning: () => window.latchIsCoreRunning().then((v) => v === true || v === 'true'),
                    setEnabled: (v) => window.latchSetEnabled(v).then(() => undefined),
                };
            })();
        )");

        /* Load the built React UI via file://.
           We MUST navigate (not set_html) because Vite's bundle uses
           <script type="module">, which only works with a real origin.

           Try two layouts:
             1. Installed:  <app>\\settings-ui\\dist\\index.html
             2. Dev tree:   <app>\\..\\settings-ui\\dist\\index.html */
        const char* candidates[] = {
            "settings-ui\\dist\\index.html",
            "..\\settings-ui\\dist\\index.html",
        };
        char abs_path[MAX_PATH] = {0};
        bool found = false;
        for (const char* c : candidates) {
            std::string joined = path_join(g_exe_dir, c);
            char tmp[MAX_PATH];
            if (GetFullPathNameA(joined.c_str(), MAX_PATH, tmp, nullptr) == 0) continue;
            std::ifstream probe(tmp, std::ios::binary);
            if (probe.is_open()) {
                strcpy_s(abs_path, MAX_PATH, tmp);
                found = true;
                break;
            }
        }
        if (!found) {
            std::string msg = "Settings UI files are missing.\n\n";
            msg += "Looked for:\n";
            for (const char* c : candidates) {
                std::string joined = path_join(g_exe_dir, c);
                char tmp[MAX_PATH] = {0};
                GetFullPathNameA(joined.c_str(), MAX_PATH, tmp, nullptr);
                msg += "  "; msg += tmp; msg += "\n";
            }
            msg += "\nIf you're building from source, run \"npm run build\" ";
            msg += "in settings-ui. If you installed Latch, the installer is broken; ";
            msg += "please re-install.";
            MessageBoxA(nullptr, msg.c_str(), "Latch Settings", MB_ICONERROR);
            return 1;
        }
        std::string url = "file:///";
        url += abs_path;  /* already absolute */
        std::replace(url.begin(), url.end(), '\\', '/');
        w.navigate(url);

        w.run();
    } catch (const std::exception& e) {
        MessageBoxA(nullptr, e.what(), "Latch Settings", MB_ICONERROR | MB_OK);
        return 1;
    }
    return 0;
}
