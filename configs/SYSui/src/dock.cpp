#include <gtk/gtk.h>
#include <gtk4-layer-shell.h>
#include <iostream>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <cstring>
#include <cmath>
#include <cctype>
#include <dirent.h>
#include <signal.h>
#include <nlohmann/json.hpp>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <thread>
#include <atomic>
#include <functional>
#include <sys/stat.h>
#include "sysui_common.h"

using json = nlohmann::json;

// ===================== НАЛАШТУВАННЯ =====================

static std::vector<std::string> ALWAYS_VISIBLE_APPS = {
    "nautilus", "kitty", "wezterm", "ignis",
    "code", "modrinth-app", "steam", "spotify"
};
static const int MAX_RECENT_APPS = 15;
static int g_icon_size = 38;   // з налаштувань (dock_icon_size)

// ===================== КЕШ ДЛЯ ОПТИМІЗАЦІЇ (АНТИ-ФРИЗ) =====================
static std::string g_active_class = "";
static bool g_no_window = false;
static bool g_fullscreen = false;   // на активному воркспейсі є fullscreen-вікно → док не показуємо

static std::map<std::string, std::string> icon_cache;
static std::map<std::string, std::string> exec_cache;

// ===================== СТАН =====================

struct AppInfo {
    std::string id;        
    std::string name;      
    std::string icon_name; 
    std::string address;   
    int         pid = 0;
    bool        is_active = false;
    bool        minimized = false;   // усі вікна застосунку сховані на док (special:mgos-dock)
    std::string min_address;         // яке з них повертати кліком
};
static const char* DOCK_STASH = "special:mgos-dock";   // прихований стіл для «сховано на док»
// Перенос вікна в сховище. Фокус не чіпаємо: Hyprland сам переводить його на сусіда в тому ж просторі,
// а на інший простір користувача не перекидаємо.
static void stash_window(const std::string& addr, const std::string& prefix = "") {
    sysui::hypr_request(prefix.empty() ? std::string("dispatch movetoworkspacesilent ") + DOCK_STASH + ",address:" + addr
                                       : "[[BATCH]]" + prefix + "dispatch movetoworkspacesilent " + DOCK_STASH + ",address:" + addr);
}
static gint64 g_no_drag_until = 0;   // після повернення вікна з доку жест «перетягнув на док» мовчить (анімація росту його вдавала)

struct RecentApp {
    std::string id;
    std::string icon_name;
    std::string exec_cmd;
};

static std::vector<RecentApp> recent_apps;

static long last_idle  = 0;
static long last_total = 0;

static int  cached_width  = 0;
static int  cached_height = 0;

static bool last_shown = true;

// ===================== ІСТОРІЯ (ПАМ'ЯТЬ) =====================

static void save_history() {
    std::string dir = std::string(getenv("HOME")) + "/.cache/megumin-os";
    system(("mkdir -p " + dir).c_str());
    std::ofstream f(dir + "/dock_history.txt");
    for (const auto& r : recent_apps) {
        f << r.id << "|" << r.icon_name << "|" << r.exec_cmd << "\n";
    }
}

static std::string make_displayable(const std::string& icon);
static std::string find_icon_for_class(const std::string& wm_class);
static void load_history() {
    std::string file = std::string(getenv("HOME")) + "/.cache/megumin-os/dock_history.txt";
    std::ifstream f(file);
    std::string line;
    while (std::getline(f, line)) {
        std::stringstream ss(line);
        std::string id, icon, exec_cmd;
        std::getline(ss, id, '|');
        std::getline(ss, icon, '|');
        std::getline(ss, exec_cmd, '|');
        if (!id.empty()) {
            if (id.rfind("steam_app_", 0) == 0) {
                std::string app_id = id.substr(10);
                exec_cmd = "steam -applaunch " + app_id;
            }
            if (!make_displayable(icon).empty()) icon = make_displayable(icon);
            else icon = find_icon_for_class(id);   // збережена назва не малюється — шукаємо заново
            { std::string fi = find_icon_for_class(id); if (!fi.empty() && fi != "application-x-executable") icon = fi; }   // іконка з теми — понад збережену
            recent_apps.push_back({id, icon, exec_cmd});
        }
    }
}

// ===================== УТИЛІТИ =====================

static std::string exec(const std::string& cmd) {
    std::string result;
    FILE* pipe = popen(cmd.c_str(), "r");
    if (!pipe) return "";
    char buf[256];
    while (fgets(buf, sizeof(buf), pipe)) result += buf;
    pclose(pipe);
    return result;
}

static std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), ::tolower);
    return s;
}

// ===================== БАЗА DESKTOP ФАЙЛІВ (завантажується один раз) =====================

struct DesktopEntry {
    std::string icon;
    std::string exec;
    std::string name;       // Name=, lower
    std::string exec_base;  // basename першого слова Exec=, lower (для збігу з /proc/<pid>/exe)
    std::string wm_class;   // StartupWMClass або WMClass
    std::string filename;   // basename без .desktop, lower
};

static std::vector<DesktopEntry> g_desktop_db;
static bool g_desktop_db_loaded = false;

static void load_desktop_db() {
    if (g_desktop_db_loaded) return;
    g_desktop_db_loaded = true;

    const char* home = getenv("HOME");
    std::string h = home ? home : "";
    // усі місця, де живуть .desktop: користувач, Flatpak, XDG_DATA_DIRS (Nix, snap, /opt-пакети тощо)
    std::vector<std::string> dirs = {h + "/.local/share/applications",
                                     h + "/.local/share/flatpak/exports/share/applications",
                                     "/var/lib/flatpak/exports/share/applications", "/var/lib/snapd/desktop/applications"};
    const char* xdd = getenv("XDG_DATA_DIRS");
    std::stringstream xs(xdd && *xdd ? xdd : "/usr/local/share:/usr/share");
    for (std::string d; std::getline(xs, d, ':');) if (!d.empty()) dirs.push_back(d + "/applications");
    std::sort(dirs.begin(), dirs.end()); dirs.erase(std::unique(dirs.begin(), dirs.end()), dirs.end());

    for (const auto& dir : dirs) {
        DIR* d = opendir(dir.c_str());
        if (!d) continue;
        struct dirent* ent;
        while ((ent = readdir(d)) != nullptr) {
            std::string name(ent->d_name);
            if (name.size() < 8) continue;
            if (name.substr(name.size()-8) != ".desktop") continue;

            std::string path = dir + "/" + name;
            std::ifstream f(path);
            if (!f.is_open()) continue;

            DesktopEntry entry;
            entry.filename = to_lower(name.substr(0, name.size()-8));

            std::string line;
            bool in_entry = false;
            while (std::getline(f, line)) {
                if (line == "[Desktop Entry]") { in_entry = true; continue; }
                if (!line.empty() && line[0] == '[') { if (in_entry) break; continue; }
                if (!in_entry) continue;

                if (line.rfind("Icon=", 0) == 0) {
                    entry.icon = line.substr(5);
                    while (!entry.icon.empty() && (entry.icon.back()=='\r'||entry.icon.back()==' ')) entry.icon.pop_back();
                } else if (line.rfind("Name=", 0) == 0) {
                    entry.name = to_lower(line.substr(5));
                } else if (line.rfind("Exec=", 0) == 0) {
                    entry.exec = line.substr(5);
                    {   // basename виконуваного файлу: «"/opt/x/app" %U» → app; «env A=1 app» → app
                        std::stringstream es(entry.exec); std::string tok;
                        while (es >> tok) {
                            if (tok == "env" || tok.find('=') != std::string::npos) continue;
                            tok.erase(std::remove(tok.begin(), tok.end(), '"'), tok.end());
                            entry.exec_base = to_lower(tok.substr(tok.find_last_of('/') + 1));
                            break;
                        }
                    }
                    // Прибираємо %u %f %F тощо
                    auto sp = entry.exec.find(' ');
                    if (sp != std::string::npos) entry.exec = entry.exec.substr(0, sp);
                    while (!entry.exec.empty() && (entry.exec.back()=='\r'||entry.exec.back()==' ')) entry.exec.pop_back();
                } else if (line.rfind("StartupWMClass=", 0) == 0 || line.rfind("WMClass=", 0) == 0) {
                    size_t eq = line.find('=');
                    entry.wm_class = to_lower(line.substr(eq+1));
                    while (!entry.wm_class.empty() && (entry.wm_class.back()=='\r'||entry.wm_class.back()==';'||entry.wm_class.back()==' ')) entry.wm_class.pop_back();
                }
            }
            if (!entry.icon.empty() || !entry.exec.empty())
                g_desktop_db.push_back(std::move(entry));
        }
        closedir(d);
    }
}

// ---------- іконки з нестандартних місць ----------
static std::map<std::string, int> g_cls_pid;   // клас → pid вікна (заповнює update_dock)

static bool icon_displayable(const std::string& icon) {
    if (icon.empty()) return false;
    if (icon[0] == '/') return access(icon.c_str(), R_OK) == 0;
    GdkDisplay* dpy = gdk_display_get_default();
    return dpy && gtk_icon_theme_has_icon(gtk_icon_theme_get_for_display(dpy), icon.c_str());
}

static bool is_img(const std::string& n) {
    std::string l = to_lower(n);
    for (const char* e : {".png", ".svg", ".xpm", ".ico", ".jpg"})
        if (l.size() > strlen(e) && l.compare(l.size() - strlen(e), strlen(e), e) == 0) return true;
    return false;
}

// Шукає файл іконки в теці (без рекурсії): точна назва, потім icon/logo/app/назва-програми
static std::string icon_in_dir(const std::string& dir, const std::vector<std::string>& names) {
    DIR* d = opendir(dir.c_str());
    if (!d) return "";
    std::string best; int best_rank = 99;
    while (dirent* e = readdir(d)) {
        std::string f = e->d_name;
        if (!is_img(f)) continue;
        std::string stem = to_lower(f.substr(0, f.find_last_of('.')));
        int rank = 99;
        for (size_t i = 0; i < names.size(); i++) if (!names[i].empty() && stem == names[i]) { rank = (int)i; break; }
        if (rank == 99 && (stem == "icon" || stem == "app" || stem == "logo")) rank = 50;
        if (rank == 99 && (stem.find("icon") != std::string::npos || stem.find("logo") != std::string::npos)) rank = 60;
        // svg/png краще за ico/xpm/jpg
        if (rank < 99 && !(f.size() > 4 && (to_lower(f.substr(f.size() - 4)) == ".png" || to_lower(f.substr(f.size() - 4)) == ".svg"))) rank += 5;
        if (rank < best_rank) { best_rank = rank; best = dir + "/" + f; }
    }
    closedir(d);
    return best;
}

// Ім'я іконки, якого немає в темі (Icon=foo, а файл десь у hicolor/pixmaps/теці програми) → шлях
static std::string icon_file_for_name(const std::string& name) {
    const char* home = getenv("HOME");
    std::string h = home ? home : "";
    std::vector<std::string> bases = {h + "/.local/share/icons/hicolor", "/usr/share/icons/hicolor", h + "/.icons",
                                      "/usr/local/share/icons/hicolor", h + "/.local/share/pixmaps", "/usr/share/pixmaps"};
    for (const char* sz : {"scalable", "512x512", "256x256", "128x128", "96x96", "64x64", "48x48", "32x32"})
        for (const auto& b : bases) {
            std::string r = icon_in_dir(b + "/" + sz + "/apps", {to_lower(name)});
            if (!r.empty() && to_lower(r).find("/" + to_lower(name) + ".") != std::string::npos) return r;
        }
    for (const auto& b : bases) {
        std::string r = icon_in_dir(b, {to_lower(name)});
        if (!r.empty() && to_lower(r).find("/" + to_lower(name) + ".") != std::string::npos) return r;
    }
    return "";
}

// Іконка поруч із програмою: /opt/App/app, AppImage, Electron (resources/app.png), …/share/icons
static std::string icon_near_exe(const std::string& exe, const std::vector<std::string>& names) {
    if (exe.empty() || exe[0] != '/') return "";
    std::string dir = exe.substr(0, exe.find_last_of('/'));
    if (dir == "/usr/bin" || dir == "/bin" || dir == "/usr/local/bin" || dir == "/usr/sbin") return "";   // там іконок немає
    for (int up = 0; up < 3 && dir.size() > 1; up++) {
        for (const std::string sub : {"", "/resources", "/icons", "/share/pixmaps", "/share/icons/hicolor/512x512/apps",
                                      "/share/icons/hicolor/256x256/apps", "/share/icons/hicolor/128x128/apps",
                                      "/share/icons/hicolor/scalable/apps", "/usr/share/pixmaps", "/usr/share/icons/hicolor/256x256/apps"}) {
            std::string r = icon_in_dir(dir + sub, names);
            if (!r.empty()) return r;
        }
        dir = dir.substr(0, dir.find_last_of('/'));
    }
    return "";
}

static std::string exe_of_pid(int pid) {
    if (pid <= 0) return "";
    char buf[4096]; ssize_t n = readlink(("/proc/" + std::to_string(pid) + "/exe").c_str(), buf, sizeof(buf) - 1);
    if (n <= 0) return "";
    buf[n] = 0;
    std::string e = buf;
    auto del = e.find(" (deleted)"); if (del != std::string::npos) e.erase(del);
    // AppImage: справжній файл — $APPIMAGE, а exe вказує в тимчасовий /tmp/.mount_*
    return e;
}

// Будь-яка «назва» іконки → те, що GTK точно намалює (ім'я з теми або існуючий файл), або ""
static std::string make_displayable(const std::string& icon) {
    if (icon_displayable(icon)) return icon;
    if (icon.empty() || icon[0] == '/') return "";
    std::string f = icon_file_for_name(icon);
    return f;
}

static std::string find_icon_for_class(const std::string& wm_class);
static std::string find_icon_for_class_raw(const std::string& wm_class);

static std::string find_icon_for_class(const std::string& wm_class) {
    std::string cls = to_lower(wm_class);
    if (icon_cache.count(cls)) return icon_cache[cls];
    std::string r = make_displayable(find_icon_for_class_raw(cls));
    int pid = g_cls_pid.count(cls) ? g_cls_pid[cls] : 0;
    std::string exe = exe_of_pid(pid);
    std::string exe_base = to_lower(exe.substr(exe.find_last_of('/') + 1));
    if (r.empty() && !exe_base.empty()) {
        // .desktop, у якого Exec — цей самий файл (вікно з власним класом: kitty --class X → kitty)
        load_desktop_db();
        for (const auto& e : g_desktop_db)
            if (!e.exec_base.empty() && e.exec_base == exe_base && !e.icon.empty()) {
                r = make_displayable(e.icon); if (!r.empty()) break;
            }
    }
    if (r.empty() && !exe.empty()) r = icon_near_exe(exe, {cls, exe_base, cls.substr(cls.find_last_of('.') + 1)});
    if (r.empty() && !exe_base.empty()) r = make_displayable(exe_base);
    // іконка з пакета теми має перевагу: .desktop може вказувати на власну (spotify-launcher), якої в темі нема, а spotify.svg — є
    if (cls.rfind("steam_app_", 0) != 0 && r != cls && icon_displayable(cls)) r = cls;   // іконка з пака теми має перевагу над hicolor/.desktop
    if (r.empty()) r = "application-x-executable";   // не «перекреслена» іконка, а звичайна «програма»
    // без pid ще можемо дізнатись більше пізніше — не кешуємо «запасну» назавжди
    if (pid > 0 || r != "application-x-executable") icon_cache[cls] = r;
    return r;
}

static std::string find_icon_for_class_raw(const std::string& wm_class) {
    std::string cls = to_lower(wm_class);

    // Steam ігри: steam_app_730 -> шукаємо іконку гри
    if (cls.rfind("steam_app_", 0) == 0) {
        std::string app_id = cls.substr(10);
        const char* home = getenv("HOME");
        std::string home_s = home ? home : "";

        static const std::vector<std::string> sizes = {"256x256","128x128","64x64","48x48","32x32","16x16"};
        for (const auto& sz : sizes) {
            std::string p = home_s + "/.local/share/icons/hicolor/" + sz + "/apps/steam_icon_" + app_id + ".png";
            if (access(p.c_str(), R_OK) == 0) { 
                return p; 
            }
        }
        // 2. Steam librarycache (завантажується при встановленні гри)
        for (const auto& ext : {".jpg", ".png"}) {
            std::string p = home_s + "/.local/share/Steam/appcache/librarycache/" + app_id + "_icon" + ext;
            if (access(p.c_str(), R_OK) == 0) return p;
        }
        // 3. Symbolic fallback (GTK знайде якщо є в темі)
        std::string icon_name = "steam_icon_" + app_id;
        return icon_name;
    }

    load_desktop_db();

    // Прохід 1: по імені файлу
    for (const auto& e : g_desktop_db) {
        if (e.filename.find(cls) != std::string::npos || cls.find(e.filename) != std::string::npos) {
            if (!e.icon.empty()) return e.icon;
        }
    }
    // Прохід 2: по StartupWMClass
    for (const auto& e : g_desktop_db) {
        if (!e.wm_class.empty()) {
            if (e.wm_class == cls || e.wm_class.find(cls) != std::string::npos || cls.find(e.wm_class) != std::string::npos) {
                if (!e.icon.empty()) return e.icon;
            }
        }
    }

    // Прохід 3: Name= (вікно «Antigravity» ↔ Name=Antigravity) і basename Exec
    for (const auto& e : g_desktop_db)
        if (!e.icon.empty() && ((!e.name.empty() && e.name == cls) || (!e.exec_base.empty() && e.exec_base == cls))) return e.icon;
    return cls;
}

static std::string find_exec_for_class(const std::string& wm_class) {
    std::string cls = to_lower(wm_class);

    if (exec_cache.count(cls)) return exec_cache[cls];
    
    // Steam ігри: запускаємо через steam -applaunch
    if (cls.rfind("steam_app_", 0) == 0) {
        std::string app_id = cls.substr(10);
        std::string exec_cmd = "steam -applaunch " + app_id;
        exec_cache[cls] = exec_cmd;
        return exec_cmd;
    }

    load_desktop_db();

    // Прохід 1: по імені файлу
    for (const auto& e : g_desktop_db) {
        if (e.filename.find(cls) != std::string::npos || cls.find(e.filename) != std::string::npos) {
            if (!e.exec.empty()) { exec_cache[cls] = e.exec; return e.exec; }
        }
    }
    // Прохід 2: по StartupWMClass
    for (const auto& e : g_desktop_db) {
        if (!e.wm_class.empty()) {
            if (e.wm_class == cls || e.wm_class.find(cls) != std::string::npos || cls.find(e.wm_class) != std::string::npos) {
                if (!e.exec.empty()) { exec_cache[cls] = e.exec; return e.exec; }
            }
        }
    }

    exec_cache[cls] = cls;
    return cls;
}


// ===================== СНІМОК ВІДКРИТИХ ПРОГРАМ (на випадок різкого вимкнення ПК) =====================
static std::string g_last_open_snapshot_sig = "\x01";

static void save_open_snapshot(const std::vector<std::string>& order, const std::map<std::string, AppInfo>& apps) {
    std::string sig;
    for (const auto& cls : order) sig += cls + ";";
    if (sig == g_last_open_snapshot_sig) return; 
    g_last_open_snapshot_sig = sig;

    std::string dir = std::string(getenv("HOME")) + "/.cache/megumin-os";
    system(("mkdir -p " + dir).c_str());
    std::ofstream f(dir + "/dock_open_snapshot.txt");
    for (const auto& cls : order) {
        const AppInfo& info = apps.at(cls);
        f << cls << "|" << info.icon_name << "|" << find_exec_for_class(cls) << "\n";
    }
}

static std::vector<RecentApp> load_open_snapshot() {
    std::vector<RecentApp> result;
    std::string file = std::string(getenv("HOME")) + "/.cache/megumin-os/dock_open_snapshot.txt";
    std::ifstream f(file);
    std::string line;
    while (std::getline(f, line)) {
        std::stringstream ss(line);
        std::string id, icon, exec_cmd;
        std::getline(ss, id, '|');
        std::getline(ss, icon, '|');
        std::getline(ss, exec_cmd, '|');
        if (!id.empty()) {
            if (id.rfind("steam_app_", 0) == 0) {
                std::string app_id = id.substr(10);
                exec_cmd = "steam -applaunch " + app_id;
            }
            { std::string fi = find_icon_for_class(id); if (!fi.empty() && fi != "application-x-executable") icon = fi; }   // іконка з теми — понад збережену
            result.push_back({id, icon, exec_cmd});
        }
    }
    return result;
}

// ===================== HYPRLAND =====================

static json get_clients() {
    std::string out = sysui::hypr_request("j/clients");
    if (out.empty()) return json::array();
    try { return json::parse(out); } catch(...) { return json::array(); }
}

static json get_active_window() {
    std::string out = sysui::hypr_request("j/activewindow");
    if (out.empty()) return json::object();
    try { return json::parse(out); } catch(...) { return json::object(); }
}

static int get_active_workspace_id() {
    std::string out = sysui::hypr_request("j/activeworkspace");
    if (out.empty()) return 1;
    try { auto d = json::parse(out); return d.value("id", 1); } catch(...) { return 1; }
}

static void get_monitor_size(int& width, int& height) {
    if (cached_width != 0) { width = cached_width; height = cached_height; return; }
    std::string out = sysui::hypr_request("j/monitors");
    try {
        auto d = json::parse(out);
        if (!d.empty()) {
            double scale = d[0].value("scale", 1.0);
            cached_width  = (int)(d[0].value("width",  1920) / scale);
            cached_height = (int)(d[0].value("height", 1080) / scale);
        }
    } catch(...) { cached_width = 1920; cached_height = 1080; }
    width  = cached_width;
    height = cached_height;
}

static void launch_app(const std::string& exec_cmd) {
    std::string cmd = exec_cmd + " >/dev/null 2>&1 &";
    system(cmd.c_str());
}

static void close_window_graceful(const std::string& address) {
    if (address.empty()) return;
    std::string cmd = "hyprctl dispatch closewindow address:" + address + " >/dev/null 2>&1 &";
    system(cmd.c_str());
}

static void close_window_force(int pid, const std::string& address, const std::string& app_id) {
    if (pid > 0) {
        std::string cmd = "kill -9 " + std::to_string(pid) + " >/dev/null 2>&1 &";
        system(cmd.c_str());
    }
    if (!app_id.empty()) {
        std::string cmd = "killall -9 " + app_id + " >/dev/null 2>&1 &";
        system(cmd.c_str());
    }
    if (!address.empty()) {
        std::string cmd = "hyprctl dispatch closewindow address:" + address + " >/dev/null 2>&1 &";
        system(cmd.c_str());
    }
}

// ===================== FORWARD DECLARATIONS =====================
struct DockState;
static gboolean update_dock(gpointer user_data);
static int dock_plate_h();                          // висота видимої частини доку (без прозорого запасу зверху)
static void dock_input_region(bool force = false);  // input region = лише плашка (вікно доку сталої висоти)
static void files_schedule();
static DockState* g_dock_state = nullptr;
static GtkWidget *g_sys_box = nullptr, *g_sys_sep = nullptr;   // CPU/RAM у доку (dock_sysmon)
namespace genie { static void grow_expect(const std::string& id); static void grow_restore(const std::string& addr); }   // запуск з доку → вікно росте з іконки (dock_genie.h)
static bool g_genie_force_dock = false;   // жест «3 пальці вниз» триває → док видно (dock_genie.h)
static void actions_attach(GtkWidget* btn);   // панель дій (ПКМ / утримання), нижче
static bool g_ap_is_open = false;    // панель дій розкрита (плашка доку виросла вгору)
static bool g_ap_busy = false;       // панель відкрита АБО ще анімується закриття → exclusive_zone заморожена (вікна не їдуть)
static bool g_ap_lp_fired = false;   // довге утримання вже відкрило панель → «clicked» після відпускання ігноруємо
static bool stash_is_open();   // Сховище відкрите → док завжди видно (визначено нижче)
static void stash_restore(const std::string& addr);   // повернути вікно з простору (картки, нижче)
static void cards_on_special(bool open);              // простір відкрили / закрили → картки
static void veil_lift(const std::string& a);           // вікно в просторі знову видиме (нижче)
static void veil_lift_all();

// ===================== ІКОНКА =====================

static GtkWidget* make_icon(const std::string& icon_name, int size) {
    GtkWidget* img;
    // Якщо іконка — це шлях до файлу (починається з /) — використовуємо GtkPicture для надійного масштабування
    if (!icon_name.empty() && icon_name[0] == '/') {
        img = gtk_picture_new_for_filename(icon_name.c_str());
        gtk_widget_set_size_request(img, size, size);
    } else {
        img = gtk_image_new_from_icon_name(icon_displayable(icon_name) ? icon_name.c_str() : "application-x-executable");
        gtk_image_set_pixel_size(GTK_IMAGE(img), size);
    }
    gtk_widget_add_css_class(img, "dock-icon");
    return img;
}


// ===================== MACOS-ЗБІЛЬШЕННЯ ІКОНОК =====================
// Кожна іконка має поточний і цільовий масштаб. Власний layout-менеджер розставляє
// іконки з трансформацією scale() з якорем знизу по центру — іконка «виростає» вгору,
// а сусіди розсуваються (ширина слоту = ширина * масштаб), як у доку macOS.
// Ціль рахується за гаусовою кривою від відстані до курсора в «незбільшених»
// координатах, тож немає дрижання від зворотного зв'язку.
struct Mag { double cur = 1.0, target = 1.0; gint64 sq_t0 = 0; };   // sq_t0 — початок пружини «здачі» (мкс)

// Пружина «здачі» вікна в іконку: (sx, sy) за часом; якір — низ по центру (як у збільшення).
// Малюється тим самим gsk-трансформом, що й збільшення — CSS-transform давав рожевий error-вузол GSK.
static bool squash_scale(Mag* m, double& sx, double& sy) {
    sx = sy = 1.0;
    if (!m || !m->sq_t0) return false;
    double t = (g_get_monotonic_time() - m->sq_t0) / 520000.0;
    if (t >= 1.0 || t < 0) { m->sq_t0 = 0; return false; }
    static const double K[][3] = {{0, 1, 1}, {0.16, 1.22, 0.62}, {0.38, 0.9, 1.16}, {0.58, 1.06, 0.95}, {0.78, 0.98, 1.02}, {1, 1, 1}};
    int i = 0; while (i < 4 && t > K[i + 1][0]) i++;
    double u = (t - K[i][0]) / (K[i + 1][0] - K[i][0]);
    u = u * u * (3 - 2 * u);
    sx = K[i][1] + (K[i + 1][1] - K[i][1]) * u;
    sy = K[i][2] + (K[i + 1][2] - K[i][2]) * u;
    return true;
}
static GtkWidget* g_mag_boxes[3] = {nullptr, nullptr, nullptr};
static GtkWidget* g_mag_window = nullptr;
static bool   g_pointer_in = false;
static double g_px = 0, g_py = 0;          // у координатах вікна
static guint  g_mag_tick = 0;

static Mag* mag_of(GtkWidget* w) { return (Mag*)g_object_get_data(G_OBJECT(w), "mag"); }
static void mag_attach(GtkWidget* w) {
    g_object_set_data_full(G_OBJECT(w), "mag", new Mag(), [](gpointer p) { delete static_cast<Mag*>(p); });
}
static double mag_max() {
    const auto& st = sysui::settings();
    return st.dock_magnify ? st.dock_magnify_pct / 100.0 : 1.0;
}
static int mag_headroom() { return mag_max() > 1.0 ? (int)std::ceil(g_icon_size * (mag_max() - 1.0)) + 6 : 0; }

static void mag_measure(GtkWidget* w, GtkOrientation o, int, int* mn, int* nt, int* mb, int* nb) {
    *mn = *nt = 0; *mb = *nb = -1;
    double acc = 0;
    for (GtkWidget* c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) {
        if (!gtk_widget_should_layout(c)) continue;
        int cm, cn;
        gtk_widget_measure(c, o, -1, &cm, &cn, nullptr, nullptr);
        // Ширина рахується БЕЗ масштабу — док не розтягується, коли іконки збільшуються
        if (o == GTK_ORIENTATION_HORIZONTAL) acc += cn;
        else { *mn = std::max(*mn, cm); *nt = std::max(*nt, cn); }
    }
    if (o == GTK_ORIENTATION_HORIZONTAL) *mn = *nt = (int)std::ceil(acc);
}

static void mag_allocate(GtkWidget* w, int width, int height, int) {
    // Збільшені слоти стискаються пропорційно, щоб уся низка лишалась у незмінній ширині:
    // іконка під курсором росте, а сусіди трохи насуваються — полиця доку не розтягується.
    double base = 0, scaled = 0;
    for (GtkWidget* c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) {
        if (!gtk_widget_should_layout(c)) continue;
        int cm, cw;
        gtk_widget_measure(c, GTK_ORIENTATION_HORIZONTAL, -1, &cm, &cw, nullptr, nullptr);
        Mag* m = mag_of(c);
        base += cw; scaled += cw * (m ? m->cur : 1.0);
    }
    double k = scaled > base && scaled > 0 ? std::max((double)width, base) / scaled : 1.0;
    double x = 0;
    for (GtkWidget* c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) {
        if (!gtk_widget_should_layout(c)) continue;
        int cm, cw;
        gtk_widget_measure(c, GTK_ORIENTATION_HORIZONTAL, -1, &cm, &cw, nullptr, nullptr);
        Mag* m = mag_of(c);
        double s = m ? m->cur : 1.0, slot = cw * s * k;
        graphene_point_t a = GRAPHENE_POINT_INIT((float)(x + slot / 2.0), (float)height);
        graphene_point_t b = GRAPHENE_POINT_INIT(-(float)cw / 2.0f, -(float)height);
        double sx, sy; squash_scale(m, sx, sy);
        GskTransform* t = gsk_transform_translate(nullptr, &a);
        t = gsk_transform_scale(t, (float)(s * sx), (float)(s * sy));
        t = gsk_transform_translate(t, &b);
        gtk_widget_allocate(c, cw, height, -1, t);
        x += slot;
    }
}

static void mag_update_targets() {
    double maxs = mag_max();
    for (GtkWidget* box : g_mag_boxes) {
        if (!box || !gtk_widget_get_mapped(box)) continue;
        std::vector<GtkWidget*> kids;
        std::vector<int> nat;
        for (GtkWidget* c = gtk_widget_get_first_child(box); c; c = gtk_widget_get_next_sibling(c)) {
            if (!gtk_widget_should_layout(c)) continue;
            int cm, cn;
            gtk_widget_measure(c, GTK_ORIENTATION_HORIZONTAL, -1, &cm, &cn, nullptr, nullptr);
            kids.push_back(c); nat.push_back(cn);
        }
        graphene_point_t pin = GRAPHENE_POINT_INIT((float)g_px, (float)g_py), pout;
        bool have = g_pointer_in && maxs > 1.0 && gtk_widget_compute_point(g_mag_window, box, &pin, &pout);
        // Курсор у збільшених координатах → у базові (без масштабу)
        double base_px = 0;
        if (have) {
            double tb = 0, ts = 0;
            for (size_t i = 0; i < kids.size(); i++) { Mag* m = mag_of(kids[i]); tb += nat[i]; ts += nat[i] * (m ? m->cur : 1.0); }
            double k = ts > tb && ts > 0 ? std::max((double)gtk_widget_get_width(box), tb) / ts : 1.0;
            double acc = 0, base = 0; bool found = false;
            if (pout.x < 0) { base_px = pout.x; found = true; }   // курсор лівіше блоку — справжня відстань
            for (size_t i = 0; i < kids.size(); i++) {
                Mag* m = mag_of(kids[i]);
                double slot = nat[i] * (m ? m->cur : 1.0) * k;
                if (!found && pout.x < acc + slot) { base_px = base + (pout.x - acc) / slot * nat[i]; found = true; }
                acc += slot; base += nat[i];
            }
            if (!found) base_px = base + (pout.x - acc);       // курсор правіше блоку
        }
        double sigma = g_icon_size * 1.6, base = 0;
        for (size_t i = 0; i < kids.size(); i++) {
            Mag* m = mag_of(kids[i]);
            if (m) {
                double d = (base + nat[i] / 2.0 - base_px) / sigma;
                m->target = have ? 1.0 + (maxs - 1.0) * std::exp(-d * d) : 1.0;
            }
            base += nat[i];
        }
    }
}

static gboolean mag_tick(GtkWidget*, GdkFrameClock*, gpointer) {
    mag_update_targets();
    bool moving = false;
    for (GtkWidget* box : g_mag_boxes) {
        if (!box) continue;
        bool changed = false;
        for (GtkWidget* c = gtk_widget_get_first_child(box); c; c = gtk_widget_get_next_sibling(c)) {
            Mag* m = mag_of(c);
            if (!m) continue;
            double d = m->target - m->cur;
            if (std::fabs(d) > 0.002) { m->cur += d * 0.3; changed = true; }
            else if (m->cur != m->target) { m->cur = m->target; changed = true; }
            if (m->sq_t0) changed = true;   // пружина ще йде — перекладати кожен кадр (останній кадр скине sq_t0)
        }
        if (changed) { gtk_widget_queue_allocate(box); moving = true; }
    }
    if (!moving) { g_mag_tick = 0; return G_SOURCE_REMOVE; }
    return G_SOURCE_CONTINUE;
}

// Скинути збільшення (док сховався з курсором над іконкою — подія «leave» не приходить,
// і раніше іконка лишалась збільшеною при наступній появі доку).
static void mag_reset() {
    g_pointer_in = false;
    for (GtkWidget* box : g_mag_boxes) {
        if (!box) continue;
        for (GtkWidget* c = gtk_widget_get_first_child(box); c; c = gtk_widget_get_next_sibling(c))
            if (Mag* m = mag_of(c)) { m->cur = 1.0; m->target = 1.0; }
        gtk_widget_queue_allocate(box);
    }
}

static void mag_kick() {
    if (!g_mag_tick && g_mag_window) g_mag_tick = gtk_widget_add_tick_callback(g_mag_window, mag_tick, nullptr, nullptr);
}

// ===================== КЛІКИ =====================

static void on_left_click(GtkButton* btn, gpointer user_data) {
    if (g_ap_lp_fired) { g_ap_lp_fired = false; return; }
    // SUPER+LMB = Мега-кіл: вбиваємо всі процеси застосунку
    GdkModifierType state = {};
    GdkDisplay* display = gdk_display_get_default();
    if (display) {
        GdkSeat* seat = gdk_display_get_default_seat(display);
        if (seat) {
            GdkDevice* pointer = gdk_seat_get_pointer(seat);
            if (pointer) {
                state = gdk_device_get_modifier_state(pointer);
            }
        }
    }

    if (state & GDK_SUPER_MASK) {
        // SUPER+ЛКМ — вбиваємо ВСЕ пов'язане з цим застосунком
        int pid = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "window-pid"));
        const char* address = (const char*)g_object_get_data(G_OBJECT(btn), "window-address");
        const char* app_id = (const char*)g_object_get_data(G_OBJECT(btn), "app-id");
        std::string addr_str = address ? address : "";
        std::string app_str  = app_id  ? app_id  : "";
        close_window_force(pid, addr_str, app_str);
        return;
    }

    // сховано на док → повертаємо вікно на поточний стіл
    const char* min_addr = (const char*)g_object_get_data(G_OBJECT(btn), "min-address");
    if (min_addr && *min_addr) { stash_restore(min_addr); return; }
    const char* address = (const char*)g_object_get_data(G_OBJECT(btn), "window-address");
    // та сама програма відкрита і на столі, і в просторі: поки простір відкритий — повертаємо вікно з простору
    // (раніше клік кидав на копію з робочого столу, а сховану відкрити було неможливо); так само, якщо
    // видима копія вже в фокусі — другий клік дістає сховану
    const char* st_addr = (const char*)g_object_get_data(G_OBJECT(btn), "stash-address");
    if (st_addr && *st_addr && (stash_is_open() || (address && g_object_get_data(G_OBJECT(btn), "is-active")))) { stash_restore(st_addr); return; }
    if (address && strlen(address) > 0) {
        std::string cmd = "hyprctl dispatch focuswindow address:" + std::string(address) + " >/dev/null 2>&1 &";
        system(cmd.c_str());
    }
}

static void on_middle_click(GtkGestureClick* gesture, int, double, double, gpointer user_data) {
    GtkWidget* btn = GTK_WIDGET(user_data);
    int pid = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "window-pid"));
    const char* address = (const char*)g_object_get_data(G_OBJECT(btn), "window-address");
    const char* app_id = (const char*)g_object_get_data(G_OBJECT(btn), "app-id");

    GdkModifierType state = gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(gesture));
    std::string addr_str = address ? address : "";
    std::string app_str  = app_id  ? app_id  : "";

    if (state & GDK_SHIFT_MASK) {
        // SHIFT+СКМ = жорсткий кіл
        close_window_force(pid, addr_str, app_str);
    } else {
        // СКМ = м'яке закриття
        close_window_graceful(addr_str);
    }
}

// ---------- #220 анімація запуску: пружинна іконка + велике скляне вікно-заставка (layer launch_splash) ----------
// Живе в процесі доку (без окремих демонів). Заставка — розміром майбутнього вікна програми (вікно того ж класу або
// запам'ятована геометрія класу; інакше 65% екрана по центру), скругленням як decoration:rounding, без обводки;
// блюр — layerrule у hyprland.conf. Зникає (fade + легке scale) на openwindow з відповідним класом або сама через 10 с.
// Перемикач — launch_anim (Налаштування → Вигляд → Ефекти). Поки заставка діє, genie-«ріст з іконки» не запускаємо.
namespace lsplash {
static GtkWidget* win = nullptr;      // заставка
static GtkWidget* box = nullptr;      // скляна плашка (анімується CSS-класами)
static GtkWidget* bicon = nullptr;    // іконка в доку, що пружинить
static std::string want;              // клас вікна, яке чекаємо (lower)
static guint t_out = 0, t_kill = 0;
static unsigned gen = 0;
static int cur_x = 0, cur_y = 0, cur_w = 0, cur_h = 0, mon_x = 0, mon_y = 0;   // поточний прямокутник заставки (відносно монітора)
static guint t_morph = 0;

static bool enabled() {
    const auto& S = sysui::settings();
    return S.launch_anim && S.animations && !S.eco_effects && !getenv("MGOS_KIOSK");
}
static std::string geom_path() { const char* h = getenv("HOME"); return std::string(h ? h : "/tmp") + "/.cache/mgos-launch-geom.json"; }
static json geom_db() {
    try { std::ifstream f(geom_path()); json j = json::parse(f); if (j.is_object()) return j; } catch (...) {}
    return json::object();
}
// запам'ятати, де з'явилось вікно класу (відносно монітора) — наступна заставка буде такого ж розміру
static void geom_save(const std::string& addr, const std::string& cls) {
    try {
        json mons = json::parse(sysui::hypr_request("j/monitors"));
        for (auto& c : json::parse(sysui::hypr_request("j/clients"))) {
            if (c.value("address", "") != addr || c.value("fullscreen", 0) != 0) continue;
            int mid = c.value("monitor", -1), mx = 0, my = 0;
            for (auto& m : mons) if (m.value("id", -2) == mid) { mx = m.value("x", 0); my = m.value("y", 0); }
            json db = geom_db();
            db[cls] = {(int)c["at"][0] - mx, (int)c["at"][1] - my, (int)c["size"][0], (int)c["size"][1]};
            std::ofstream(geom_path()) << db.dump();
            return;
        }
    } catch (...) {}
}
static void stop_bounce() {
    if (!bicon) return;
    gtk_widget_remove_css_class(bicon, "spring-launch");
    g_object_unref(bicon); bicon = nullptr;
}
static void destroy_now() {
    if (t_morph) { g_source_remove(t_morph); t_morph = 0; }
    if (t_kill) { g_source_remove(t_kill); t_kill = 0; }
    if (win) { gtk_window_destroy(GTK_WINDOW(win)); win = nullptr; box = nullptr; }
}
// плавне зникнення: заставка розчиняється і трохи збільшується, потім шар знищується
static void hide() {
    want.clear();
    if (t_out) { g_source_remove(t_out); t_out = 0; }
    stop_bounce();
    if (!win) return;
    if (box) { gtk_widget_remove_css_class(box, "ls-in"); gtk_widget_add_css_class(box, "ls-out"); }
    if (t_kill) g_source_remove(t_kill);
    t_kill = g_timeout_add(380, [](gpointer) -> gboolean { t_kill = 0; destroy_now(); return G_SOURCE_REMOVE; }, nullptr);
}
static void ensure_css(int radius) {
    static GtkCssProvider* p = nullptr;
    if (!p) {
        p = gtk_css_provider_new();
        gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(p), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 2);
    }
    std::string css =
        "window.ls-win { background: transparent; }"
        ".launch-splash { background: rgba(30, 30, 38, 0.30); border: none; box-shadow: none; padding: 0;"
        "  border-radius: " + std::to_string(radius) + "px;"
        "  transition: opacity 260ms cubic-bezier(0.22,1,0.36,1), transform 340ms cubic-bezier(0.34,1.4,0.64,1);"
        "  opacity: 0; transform: scale(0.94); }"
        ".launch-splash.ls-in { opacity: 1; transform: none; }"
        ".launch-splash.ls-out { opacity: 0; transform: scale(1.035); transition: opacity 340ms ease-out, transform 340ms ease-out; }"
        ".launch-splash label { color: rgba(255,255,255,0.92); font-size: 17px; font-weight: 600; }";
    gtk_css_provider_load_from_string(p, css.c_str());
}
// тонка біла дуга з градієнтним хвостом, що плавно обертається
static void draw_arc(GtkDrawingArea*, cairo_t* cr, int w, int h, gpointer) {
    double t = g_get_monotonic_time() / 1e6;
    double cx = w / 2.0, cy = h / 2.0, r = std::min(w, h) / 2.0 - 3;
    double head = fmod(t * 2 * M_PI / 0.95, 2 * M_PI);              // оберт ≈ 0,95 с
    double len = M_PI * (0.95 + 0.35 * sin(t * 2.2));               // дуга «дихає»
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_width(cr, 3.0);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.10);                        // ледь видима доріжка
    cairo_arc(cr, cx, cy, r, 0, 2 * M_PI); cairo_stroke(cr);
    const int N = 48;
    for (int i = 0; i < N; i++) {                                    // хвіст: від прозорого до білого
        double a0 = head - len + len * i / N, a1 = head - len + len * (i + 1) / N + 0.01;
        double k = (i + 1.0) / N;
        cairo_set_source_rgba(cr, 1, 1, 1, 0.95 * k * k);
        cairo_arc(cr, cx, cy, r, a0, a1); cairo_stroke(cr);
    }
}
static void show(const std::string& id, const std::string& icon_name, const std::string& title, GtkWidget* dock_icon) {
    if (!enabled() || id.empty()) return;
    destroy_now();
    if (t_out) { g_source_remove(t_out); t_out = 0; }
    stop_bounce();
    want = to_lower(id); gen++;
    if (dock_icon) { bicon = GTK_WIDGET(g_object_ref(dock_icon)); gtk_widget_add_css_class(bicon, "spring-launch"); }
    // геометрія: монітор під фокусом; вікно того ж класу / запам'ятована / 65% по центру
    int mx = 0, my = 0, mw = 1920, mh = 1080, gx = -1, gy = 0, gw = 0, gh = 0, radius = 12;
    try {
        for (auto& m : json::parse(sysui::hypr_request("j/monitors"))) if (m.value("focused", false)) {
            double sc = m.value("scale", 1.0), pw = m.value("width", 1920), ph = m.value("height", 1080);
            if (m.value("transform", 0) % 2) std::swap(pw, ph);
            mx = m.value("x", 0); my = m.value("y", 0); mw = (int)std::lround(pw / sc); mh = (int)std::lround(ph / sc);
        }
        radius = json::parse(sysui::hypr_request("j/getoption decoration:rounding")).value("int", 12);
        for (auto& c : json::parse(sysui::hypr_request("j/clients"))) {
            if (to_lower(c.value("class", "")) == want && c.value("fullscreen", 0) == 0 && c["workspace"].value("id", 0) > 0) {
                gw = c["size"][0]; gh = c["size"][1]; gx = (int)c["at"][0] - mx; gy = (int)c["at"][1] - my; break;
            }
        }
        if (gx < 0) { json db = geom_db(); if (db.contains(want)) { gx = db[want][0]; gy = db[want][1]; gw = db[want][2]; gh = db[want][3]; } }
    } catch (...) {}
    try {   // порожній воркспейс: тайлінг дасть вікну всю робочу область (за вирахуванням барів і gaps_out)
        int wsid = 0; double sc = 1; json rsv;
        for (auto& m : json::parse(sysui::hypr_request("j/monitors"))) if (m.value("focused", false)) { wsid = m["activeWorkspace"].value("id", 0); rsv = m.value("reserved", json::array()); }
        int tiled = 0;
        for (auto& c : json::parse(sysui::hypr_request("j/clients"))) if (c["workspace"].value("id", -1) == wsid && !c.value("floating", false) && c.value("mapped", true)) tiled++;
        if (wsid > 0 && tiled == 0 && rsv.is_array() && rsv.size() == 4) {
            int go = json::parse(sysui::hypr_request("j/getoption general:gaps_out")).value("custom", std::string("")).empty() ? 0 : 0;
            (void)go; (void)sc;
            std::string gs = json::parse(sysui::hypr_request("j/getoption general:gaps_out")).value("custom", std::string("10 10 10 10"));
            int g = 10; try { g = std::stoi(gs); } catch (...) {}
            gx = (int)rsv[0] + g; gy = (int)rsv[1] + g; gw = mw - (int)rsv[0] - (int)rsv[2] - 2 * g; gh = mh - (int)rsv[1] - (int)rsv[3] - 2 * g;
        }
    } catch (...) {}
    if (gx < 0 || gy < 0 || gw < 120 || gh < 120 || gx + gw > mw + 4 || gy + gh > mh + 4) {
        gw = mw * 65 / 100; gh = mh * 65 / 100; gx = (mw - gw) / 2; gy = (mh - gh) / 2;
    }
    cur_x = gx; cur_y = gy; cur_w = gw; cur_h = gh; mon_x = mx; mon_y = my;
    ensure_css(radius);
    win = gtk_window_new();
    gtk_widget_add_css_class(win, "ls-win");
    gtk_window_set_decorated(GTK_WINDOW(win), FALSE);
    gtk_layer_init_for_window(GTK_WINDOW(win));
    gtk_layer_set_namespace(GTK_WINDOW(win), "launch_splash");
    gtk_layer_set_layer(GTK_WINDOW(win), GTK_LAYER_SHELL_LAYER_TOP);
    gtk_layer_set_keyboard_mode(GTK_WINDOW(win), GTK_LAYER_SHELL_KEYBOARD_MODE_NONE);
    gtk_layer_set_exclusive_zone(GTK_WINDOW(win), -1);
    gtk_layer_set_anchor(GTK_WINDOW(win), GTK_LAYER_SHELL_EDGE_TOP, TRUE);
    gtk_layer_set_anchor(GTK_WINDOW(win), GTK_LAYER_SHELL_EDGE_LEFT, TRUE);
    gtk_layer_set_margin(GTK_WINDOW(win), GTK_LAYER_SHELL_EDGE_TOP, gy);
    gtk_layer_set_margin(GTK_WINDOW(win), GTK_LAYER_SHELL_EDGE_LEFT, gx);
    gtk_widget_set_size_request(win, gw, gh);
    box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(box, "launch-splash");
    gtk_widget_set_can_target(box, FALSE);
    GtkWidget* inner = gtk_box_new(GTK_ORIENTATION_VERTICAL, 18);
    gtk_widget_set_valign(inner, GTK_ALIGN_CENTER); gtk_widget_set_vexpand(inner, TRUE);
    gtk_widget_set_halign(inner, GTK_ALIGN_CENTER);
    GtkWidget* img = gtk_image_new_from_icon_name(icon_displayable(icon_name) ? icon_name.c_str() : "application-x-executable");
    gtk_image_set_pixel_size(GTK_IMAGE(img), std::clamp(std::min(gw, gh) / 4, 72, 144));
    gtk_box_append(GTK_BOX(inner), img);
    GtkWidget* lbl = gtk_label_new(title.c_str());
    gtk_label_set_ellipsize(GTK_LABEL(lbl), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(lbl), 32);
    gtk_box_append(GTK_BOX(inner), lbl);
    GtkWidget* spin = gtk_drawing_area_new();
    gtk_widget_set_size_request(spin, 34, 34);
    gtk_widget_set_halign(spin, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(spin, 6);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(spin), draw_arc, nullptr, nullptr);
    gtk_widget_add_tick_callback(spin, [](GtkWidget* w, GdkFrameClock*, gpointer) -> gboolean { gtk_widget_queue_draw(w); return G_SOURCE_CONTINUE; }, nullptr, nullptr);
    gtk_box_append(GTK_BOX(inner), spin);
    gtk_box_append(GTK_BOX(box), inner);
    gtk_window_set_child(GTK_WINDOW(win), box);
    if (sysui::settings().liquid_glass != "off") sysui::plate_track(win, box, "launch_splash", radius);   // плита для mgos-glass: кожен кадр слідує за box (scale/morph), при unmap файл видаляється
    gtk_window_present(GTK_WINDOW(win));
    if (GdkSurface* s = gtk_native_get_surface(GTK_NATIVE(win))) {   // кліки проходять крізь заставку
        cairo_region_t* r = cairo_region_create(); gdk_surface_set_input_region(s, r); cairo_region_destroy(r);
    }
    g_timeout_add(40, [](gpointer d) -> gboolean {   // перший кадр прихований, далі пружна поява
        if (GPOINTER_TO_UINT(d) == gen && box) gtk_widget_add_css_class(box, "ls-in");
        return G_SOURCE_REMOVE;
    }, GUINT_TO_POINTER(gen));
    t_out = g_timeout_add_seconds(10, [](gpointer) -> gboolean { t_out = 0; hide(); return G_SOURCE_REMOVE; }, nullptr);
}
struct Morph { int x0, y0, w0, h0, x1, y1, w1, h1; gint64 t0; unsigned g; };
static gboolean morph_step(gpointer d) {
    auto* m = (Morph*)d;
    if (m->g != gen || !win) { t_morph = 0; delete m; return G_SOURCE_REMOVE; }
    double k = std::min(1.0, (g_get_monotonic_time() - m->t0) / 280000.0);
    double e = 1 - pow(1 - k, 3);   // ease-out cubic
    auto L = [&](int a, int b) { return (int)std::lround(a + (b - a) * e); };
    cur_x = L(m->x0, m->x1); cur_y = L(m->y0, m->y1); cur_w = L(m->w0, m->w1); cur_h = L(m->h0, m->h1);
    gtk_layer_set_margin(GTK_WINDOW(win), GTK_LAYER_SHELL_EDGE_TOP, cur_y);
    gtk_layer_set_margin(GTK_WINDOW(win), GTK_LAYER_SHELL_EDGE_LEFT, cur_x);
    gtk_widget_set_size_request(win, cur_w, cur_h);
    if (k >= 1.0) { t_morph = 0; delete m; g_timeout_add(60, [](gpointer) -> gboolean { hide(); return G_SOURCE_REMOVE; }, nullptr); return G_SOURCE_REMOVE; }
    return G_SOURCE_CONTINUE;
}
// openwindow>>ADDR,WS,CLASS — та сама відповідність класу, що й у genie::grow_on_open
static void on_open(const std::string& addr, const std::string& cls) {
    if (want.empty()) return;
    std::string c = to_lower(cls);
    if (c.empty() || (c != want && c.find(want) == std::string::npos && want.find(c) == std::string::npos)) return;
    std::string wcls = want; want.clear();
    // реальна (фінальна) геометрія вікна після тайлінгу: заставка пливе до неї, а не стоїть де вгадали
    bool morphing = false;
    try {
        for (auto& cl : json::parse(sysui::hypr_request("j/clients"))) {
            if (cl.value("address", "") != addr) continue;
            if (win && cl.value("fullscreen", 0) == 0 && cl["size"][0].get<int>() > 50) {
                if (t_morph) g_source_remove(t_morph);
                auto* m = new Morph{cur_x, cur_y, cur_w, cur_h, (int)cl["at"][0] - mon_x, (int)cl["at"][1] - mon_y, (int)cl["size"][0], (int)cl["size"][1], g_get_monotonic_time(), gen};
                if (t_out) { g_source_remove(t_out); t_out = 0; }
                stop_bounce();
                t_morph = g_timeout_add(8, morph_step, m);
                morphing = true;
            }
            break;
        }
    } catch (...) {}
    if (!morphing) g_timeout_add(220, [](gpointer) -> gboolean { hide(); return G_SOURCE_REMOVE; }, nullptr);
    auto* ac = new std::pair<std::string, std::string>(addr, wcls);
    g_timeout_add(900, [](gpointer d) -> gboolean {
        auto* p = (std::pair<std::string, std::string>*)d; geom_save(p->first, p->second); delete p; return G_SOURCE_REMOVE;
    }, ac);
}
}  // namespace lsplash

static void on_recent_click(GtkButton* btn, gpointer user_data) {
    const char* cmd = (const char*)g_object_get_data(G_OBJECT(btn), "exec-cmd");
    GtkWidget* vbox = gtk_button_get_child(btn);
    GtkWidget* icon = vbox ? gtk_widget_get_first_child(vbox) : nullptr;
    if (cmd) {
        const char* id = (const char*)g_object_get_data(G_OBJECT(btn), "app-id");
        if (id && lsplash::enabled()) {
            std::string ic = find_icon_for_class(id);
            const char* tt = gtk_widget_get_tooltip_text(GTK_WIDGET(btn));
            lsplash::show(id, ic, tt ? tt : id, icon);
            launch_app(cmd);
            return;   // пружина + заставка замість старого підскоку і genie-росту
        }
        if (id) genie::grow_expect(id);
        launch_app(cmd);
    }
    // Іконка підстрибує, поки програма запускається (як у macOS)
    if (icon) {
        gtk_widget_add_css_class(icon, "bounce");
        g_timeout_add(2300, [](gpointer w) -> gboolean {
            gtk_widget_remove_css_class(GTK_WIDGET(w), "bounce");
            g_object_unref(w);
            return G_SOURCE_REMOVE;
        }, g_object_ref(icon));
    }
}

// ОБРОБНИК: Видалення з recent на СКМ + негайне оновлення UI
static void on_recent_middle_click(GtkGestureClick* gesture, int, double, double, gpointer user_data) {
    GtkWidget* btn = GTK_WIDGET(user_data);
    const char* app_id = (const char*)g_object_get_data(G_OBJECT(btn), "app-id");
    if (!app_id) return;

    std::string target_id = app_id;
    
    // Вирізаємо прогу зі списку
    recent_apps.erase(
        std::remove_if(recent_apps.begin(), recent_apps.end(),
            [&](const RecentApp& r) { return r.id == target_id; }),
        recent_apps.end()
    );
    
    // Зберігаємо змінений стан
    save_history();

    // Негайно оновлюємо UI дока
    if (g_dock_state) g_idle_add(update_dock, g_dock_state);
}

// ===================== ПОПАП ВІКОН ЗАСТОСУНКУ (при наведенні, ≥2 вікон) =====================
// Знімків вікон немає (без headless-виходів/демонів) → запасний варіант: іконка + заголовок.
struct WinHover { GtkWidget* btn = nullptr; GtkWidget* pop = nullptr; guint show_t = 0, hide_t = 0; };

static void winpop_cancel(WinHover* h) {
    if (h->show_t) { g_source_remove(h->show_t); h->show_t = 0; }
    if (h->hide_t) { g_source_remove(h->hide_t); h->hide_t = 0; }
}
static void winpop_close(WinHover* h) {
    if (h->pop) { gtk_popover_popdown(GTK_POPOVER(h->pop)); gtk_widget_unparent(h->pop); h->pop = nullptr; }
}
static void winpop_schedule_hide(WinHover* h) {
    if (h->show_t) { g_source_remove(h->show_t); h->show_t = 0; }
    if (h->hide_t) g_source_remove(h->hide_t);
    h->hide_t = g_timeout_add(350, [](gpointer p) -> gboolean {
        auto* h = static_cast<WinHover*>(p); h->hide_t = 0; winpop_close(h); return G_SOURCE_REMOVE; }, h);
}
static void winpop_cancel_hide(WinHover* h) {
    if (h->hide_t) { g_source_remove(h->hide_t); h->hide_t = 0; }
}
static void winpop_show(WinHover* h) {
    if (g_ap_is_open) return;   // поки розкрита панель дій — без попапу мініатюр
    const char* js = (const char*)g_object_get_data(G_OBJECT(h->btn), "wins");
    json wins = js ? json::parse(js, nullptr, false) : json();
    if (!wins.is_array() || wins.size() < 2) return;
    winpop_close(h);
    const char* app = (const char*)g_object_get_data(G_OBJECT(h->btn), "app-id");
    std::string icon = app ? find_icon_for_class(app) : "";
    GtkWidget* pop = gtk_popover_new();
    gtk_widget_set_parent(pop, h->btn);
    gtk_popover_set_autohide(GTK_POPOVER(pop), FALSE);
    gtk_popover_set_has_arrow(GTK_POPOVER(pop), FALSE);
    gtk_popover_set_position(GTK_POPOVER(pop), GTK_POS_TOP);
    gtk_widget_add_css_class(pop, "stash-pop");
    GtkWidget* v = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    for (auto& w : wins) {
        std::string addr = w.value("address", ""), title = w.value("title", "");
        if (title.empty()) title = app ? app : "";
        GtkWidget* row = gtk_button_new();
        gtk_widget_add_css_class(row, "win-row");
        GtkWidget* hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        gtk_box_append(GTK_BOX(hb), make_icon(icon, 28));
        GtkWidget* lb = gtk_label_new(title.c_str());
        gtk_label_set_ellipsize(GTK_LABEL(lb), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(lb), 34);
        gtk_label_set_xalign(GTK_LABEL(lb), 0);
        gtk_box_append(GTK_BOX(hb), lb);
        gtk_button_set_child(GTK_BUTTON(row), hb);
        g_object_set_data_full(G_OBJECT(row), "addr", g_strdup(addr.c_str()), g_free);
        g_object_set_data(G_OBJECT(row), "stashed", GINT_TO_POINTER(w.value("stashed", false) ? 1 : 0));
        g_object_set_data(G_OBJECT(row), "hover", h);
        g_signal_connect(row, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer) {
            const char* a = (const char*)g_object_get_data(G_OBJECT(b), "addr");
            auto* h = (WinHover*)g_object_get_data(G_OBJECT(b), "hover");
            if (a && *a) {
                if (g_object_get_data(G_OBJECT(b), "stashed")) stash_restore(a);   // згорнуте → повернути
                else sysui::hypr_request(std::string("dispatch focuswindow address:") + a);   // сам перемкне стіл
            }
            winpop_cancel(h); winpop_close(h);
        }), nullptr);
        gtk_box_append(GTK_BOX(v), row);
    }
    gtk_popover_set_child(GTK_POPOVER(pop), v);
    GtkEventController* mc = gtk_event_controller_motion_new();
    g_signal_connect(mc, "enter", G_CALLBACK(+[](GtkEventControllerMotion*, double, double, gpointer p) { winpop_cancel_hide((WinHover*)p); }), h);
    g_signal_connect(mc, "leave", G_CALLBACK(+[](GtkEventControllerMotion*, gpointer p) { winpop_schedule_hide((WinHover*)p); }), h);
    gtk_widget_add_controller(pop, mc);
    h->pop = pop;
    gtk_popover_popup(GTK_POPOVER(pop));
}
static void winpop_attach(GtkWidget* btn) {
    auto* h = new WinHover(); h->btn = btn;
    g_object_set_data_full(G_OBJECT(btn), "winhover", h, [](gpointer p) {
        auto* h = static_cast<WinHover*>(p); winpop_cancel(h); winpop_close(h); delete h; });
    GtkEventController* mc = gtk_event_controller_motion_new();
    g_signal_connect(mc, "enter", G_CALLBACK(+[](GtkEventControllerMotion*, double, double, gpointer p) {
        auto* h = (WinHover*)p; winpop_cancel_hide(h);
        if (h->pop || h->show_t) return;
        h->show_t = g_timeout_add(250, [](gpointer p) -> gboolean {
            auto* h = static_cast<WinHover*>(p); h->show_t = 0; winpop_show(h); return G_SOURCE_REMOVE; }, h);
    }), h);
    g_signal_connect(mc, "leave", G_CALLBACK(+[](GtkEventControllerMotion*, gpointer p) { winpop_schedule_hide((WinHover*)p); }), h);
    gtk_widget_add_controller(btn, mc);
}

// ===================== СТАН ДОКА =====================

struct DockState {
    GtkWidget* dock_box;         
    GtkWidget* recent_box;       
    GtkWidget* separator;        
    GtkWidget* ws_label;         
    GtkWidget* cpu_label;
    GtkWidget* ram_label;
    GtkWidget* revealer;         
    GtkWidget* window;

    std::map<std::string, GtkWidget*> current_items;
    std::vector<GtkWidget*> recent_items;
    std::string last_recent_sig = "\x01"; 
};

// ===================== ОНОВЛЕННЯ ДОКА =====================


// Кількість крапок під іконкою = кількість вікон програми (клас .mac-dot, до 6)
static void win_dots_set(GtkWidget* box, int n) {
    n = std::max(1, std::min(n, 6));
    int have = 0;
    for (GtkWidget* c = gtk_widget_get_first_child(box); c; c = gtk_widget_get_next_sibling(c)) have++;
    while (have > n) { gtk_box_remove(GTK_BOX(box), gtk_widget_get_last_child(box)); have--; }
    while (have < n) {
        GtkWidget* d = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        gtk_widget_add_css_class(d, "mac-dot");
        gtk_box_append(GTK_BOX(box), d); have++;
    }
}

static gboolean update_dock(gpointer user_data) {
    auto* state = static_cast<DockState*>(user_data);
    
    std::string old_history = "";
    for(auto& r : recent_apps) old_history += r.id;

    json clients     = get_clients();
    json active_info = get_active_window();
    std::string active_addr = active_info.value("address", "");
    
    g_active_class = to_lower(active_info.value("class", ""));
    g_no_window = !active_info.contains("address") || active_addr.empty();

    // FULLSCREEN: Hyprland 0.4x+ віддає "fullscreen": 0 (нема) / 1 (maximize) / 2 (fullscreen),
    // старіші версії — bool. Ховаємо док лише на справжньому fullscreen (2 або true),
    // maximize залишає док як був.
    g_fullscreen = false;
    if (!g_no_window && active_info.contains("fullscreen")) {
        const auto& fs = active_info["fullscreen"];
        if (fs.is_number_integer()) g_fullscreen = fs.get<int>() >= 2;
        else if (fs.is_boolean())   g_fullscreen = fs.get<bool>() && active_info.value("fullscreenMode", 0) != 1;
    }

    std::vector<json> sorted_clients(clients.begin(), clients.end());
    std::sort(sorted_clients.begin(), sorted_clients.end(), [](const json& a, const json& b) {
        return a.value("workspace", json{{"id", 0}}).value("id", 0) <
               b.value("workspace", json{{"id", 0}}).value("id", 0);
    });

    std::map<std::string, AppInfo> new_apps;
    std::vector<std::string> order;
    std::map<std::string, json> wins_by;   // клас → вікна (адреса, заголовок) для лічильника і попапу

    for (auto& w : sorted_clients) {
        std::string cls     = to_lower(w.value("class", ""));
        std::string initial = to_lower(w.value("initialClass", ""));
        std::string addr    = w.value("address", "");
        int         pid     = w.value("pid", 0);
        bool        active  = (addr == active_addr);

        if (cls.empty()) continue;
        if (!g_cls_pid.count(cls)) g_cls_pid[cls] = pid;
        bool stashed = w.value("workspace", json::object()).value("name", "") == DOCK_STASH;
        { json& arr = wins_by[cls]; if (!arr.is_array()) arr = json::array();
          arr.push_back({{"address", addr}, {"title", w.value("title", "")}, {"stashed", stashed}}); }

        if (new_apps.find(cls) == new_apps.end()) {
            AppInfo info;
            info.id        = cls;
            info.name      = cls;
            info.icon_name = find_icon_for_class(cls);
            info.address   = addr;
            info.pid       = pid;
            info.is_active = active;
            info.minimized = stashed;
            if (stashed) info.min_address = addr;
            new_apps[cls]  = info;
            order.push_back(cls);
        } else {
            AppInfo& ex = new_apps[cls];
            if (!stashed) {
                if (ex.minimized) { ex.address = addr; ex.pid = pid; }   // є видиме вікно — клік фокусує його
                ex.minimized = false;
            } else if (ex.min_address.empty()) ex.min_address = addr;
            if (active) {
                new_apps[cls].is_active = true;
                new_apps[cls].address   = addr;
                new_apps[cls].pid       = pid;
            }
        }
    }

    save_open_snapshot(order, new_apps);

    for (auto& [cls, widget] : state->current_items) {
        if (new_apps.find(cls) == new_apps.end()) {
            bool already = false;
            for (auto& r : recent_apps) if (r.id == cls) { already = true; break; }
            if (!already) {
                RecentApp ra;
                ra.id        = cls;
                ra.icon_name = find_icon_for_class(cls);
                ra.exec_cmd  = find_exec_for_class(cls);
                recent_apps.insert(recent_apps.begin(), ra);
                if ((int)recent_apps.size() > MAX_RECENT_APPS) recent_apps.resize(MAX_RECENT_APPS);
            }
        }
    }
    
    recent_apps.erase(std::remove_if(recent_apps.begin(), recent_apps.end(),
        [&](const RecentApp& r) { return new_apps.count(r.id) > 0; }),
        recent_apps.end());

    std::string new_history = "";
    for(auto& r : recent_apps) new_history += r.id;
    if (old_history != new_history) save_history();

    for (auto it = state->current_items.begin(); it != state->current_items.end(); ) {
        if (new_apps.find(it->first) == new_apps.end()) {
            gtk_box_remove(GTK_BOX(state->dock_box), it->second);
            it = state->current_items.erase(it);
        } else {
            ++it;
        }
    }

    for (const auto& cls : order) {
        const AppInfo& info = new_apps[cls];
        if (state->current_items.find(cls) == state->current_items.end()) {
            GtkWidget* btn = gtk_button_new();
            gtk_widget_add_css_class(btn, "dock-item");
            mag_attach(btn);
            gtk_widget_add_css_class(btn, "running");
            if (info.is_active) gtk_widget_add_css_class(btn, "active");

            GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
            gtk_widget_set_valign(vbox, GTK_ALIGN_CENTER);
            
            GtkWidget* icon = make_icon(info.icon_name, g_icon_size);
            gtk_box_append(GTK_BOX(vbox), icon);
            
            GtkWidget* cnt = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);   // крапки: 1 вікно = 1 крапка
            gtk_widget_add_css_class(cnt, "win-dots");
            gtk_widget_set_halign(cnt, GTK_ALIGN_CENTER);
            win_dots_set(cnt, 1);
            g_object_set_data(G_OBJECT(btn), "count-label", cnt);
            gtk_box_append(GTK_BOX(vbox), cnt);

            gtk_button_set_child(GTK_BUTTON(btn), vbox);
            // winpop_attach(btn);  // власник: попап зі списком вікон прибрано (дублює панель ПКМ)

            gtk_widget_set_tooltip_text(btn, info.name.c_str());
            gtk_widget_set_cursor_from_name(btn, "pointer");

            g_object_set_data_full(G_OBJECT(btn), "window-address", g_strdup(info.address.c_str()), g_free);
            g_object_set_data(G_OBJECT(btn), "window-pid", GINT_TO_POINTER(info.pid));
            g_object_set_data_full(G_OBJECT(btn), "app-id", g_strdup(info.id.c_str()), g_free);
            g_object_set_data_full(G_OBJECT(btn), "min-address", g_strdup(info.minimized ? info.min_address.c_str() : ""), g_free);
            g_object_set_data_full(G_OBJECT(btn), "stash-address", g_strdup(info.min_address.c_str()), g_free);
            g_object_set_data(G_OBJECT(btn), "is-active", GINT_TO_POINTER(info.is_active ? 1 : 0));
            if (info.minimized) gtk_widget_add_css_class(btn, "minimized");

            g_signal_connect(btn, "clicked", G_CALLBACK(on_left_click), NULL);

            GtkGesture* gmid = gtk_gesture_click_new();
            gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(gmid), 2);
            g_signal_connect(gmid, "released", G_CALLBACK(on_middle_click), btn);
            gtk_widget_add_controller(btn, GTK_EVENT_CONTROLLER(gmid));
            actions_attach(btn);

            gtk_box_append(GTK_BOX(state->dock_box), btn);
            state->current_items[cls] = btn;
        } else {
            GtkWidget* btn = state->current_items[cls];
            g_object_set_data_full(G_OBJECT(btn), "window-address", g_strdup(info.address.c_str()), g_free);
            g_object_set_data(G_OBJECT(btn), "window-pid", GINT_TO_POINTER(info.pid));
            g_object_set_data_full(G_OBJECT(btn), "app-id", g_strdup(info.id.c_str()), g_free);

            if (info.is_active) gtk_widget_add_css_class(btn, "active");
            else gtk_widget_remove_css_class(btn, "active");
            g_object_set_data_full(G_OBJECT(btn), "min-address", g_strdup(info.minimized ? info.min_address.c_str() : ""), g_free);
            g_object_set_data_full(G_OBJECT(btn), "stash-address", g_strdup(info.min_address.c_str()), g_free);
            g_object_set_data(G_OBJECT(btn), "is-active", GINT_TO_POINTER(info.is_active ? 1 : 0));
            if (info.minimized) gtk_widget_add_css_class(btn, "minimized");
            else gtk_widget_remove_css_class(btn, "minimized");
        }
        {
            GtkWidget* btn = state->current_items[cls];
            const json& arr = wins_by[cls];
            g_object_set_data_full(G_OBJECT(btn), "wins", g_strdup(arr.dump().c_str()), g_free);
            if (GtkWidget* cnt = (GtkWidget*)g_object_get_data(G_OBJECT(btn), "count-label"))
                win_dots_set(cnt, (int)arr.size());
        }
    }

    // «Недавні програми»: вимкнено — секції немає; інакше лише перші N (історія все одно ведеться)
    const auto& dst = sysui::settings();
    size_t recent_n = dst.dock_recent ? std::min(recent_apps.size(), (size_t)dst.dock_recent_count) : 0;
    std::string new_recent_sig = dst.dock_recent ? "on" + std::to_string(recent_n) + ":" : "off:";
    for (size_t i = 0; i < recent_n; ++i) new_recent_sig += recent_apps[i].id + ";";

    if (new_recent_sig != state->last_recent_sig) {
        state->last_recent_sig = new_recent_sig;

        GtkWidget* child = gtk_widget_get_first_child(state->recent_box);
        while (child) {
            GtkWidget* next = gtk_widget_get_next_sibling(child);
            gtk_box_remove(GTK_BOX(state->recent_box), child);
            child = next;
        }
        state->recent_items.clear();

        if (recent_n > 0) {
            gtk_widget_set_visible(state->recent_box, TRUE);
            GtkWidget* sep = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
            gtk_widget_add_css_class(sep, "dock-separator");
            gtk_widget_set_size_request(sep, 2, -1);
            gtk_widget_set_valign(sep, GTK_ALIGN_FILL);
            gtk_box_append(GTK_BOX(state->recent_box), sep);

            for (size_t ri = 0; ri < recent_n; ++ri) {
                const auto& ra = recent_apps[ri];
                GtkWidget* btn = gtk_button_new();
                gtk_widget_add_css_class(btn, "dock-item");
                mag_attach(btn);
                gtk_widget_add_css_class(btn, "recent");

                GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
                gtk_widget_set_valign(vbox, GTK_ALIGN_CENTER);
                
                GtkWidget* icon = make_icon(ra.icon_name, g_icon_size);
                gtk_box_append(GTK_BOX(vbox), icon);
                
                GtkWidget* dot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
                gtk_widget_add_css_class(dot, "mac-dot");
                gtk_widget_set_halign(dot, GTK_ALIGN_CENTER);
                gtk_box_append(GTK_BOX(vbox), dot);
                
                gtk_button_set_child(GTK_BUTTON(btn), vbox);

                gtk_widget_set_tooltip_text(btn, ra.id.c_str());
                gtk_widget_set_cursor_from_name(btn, "pointer");

                g_object_set_data_full(G_OBJECT(btn), "exec-cmd", g_strdup(ra.exec_cmd.c_str()), g_free);
                g_object_set_data_full(G_OBJECT(btn), "app-id", g_strdup(ra.id.c_str()), g_free);

                g_signal_connect(btn, "clicked", G_CALLBACK(on_recent_click), NULL);

                // ПРИКРІПЛЯЄМО ЖЕСТ СЕРЕДНЬОГО КЛІКУ ДЛЯ ВИДАЛЕННЯ
                GtkGesture* gmid = gtk_gesture_click_new();
                gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(gmid), 2);
                g_signal_connect(gmid, "released", G_CALLBACK(on_recent_middle_click), btn);
                gtk_widget_add_controller(btn, GTK_EVENT_CONTROLLER(gmid));

                gtk_box_append(GTK_BOX(state->recent_box), btn);
                state->recent_items.push_back(btn);
            }
        } else {
            gtk_widget_set_visible(state->recent_box, FALSE);
        }
    }

    return G_SOURCE_REMOVE;
}

// ===================== ВОРКСПЕЙС =====================
static gboolean update_workspace(gpointer user_data) {
    GtkLabel* label = GTK_LABEL(user_data);
    int ws = get_active_workspace_id();
    std::string txt = "ㅤ ㅤ " + std::to_string(ws);
    gtk_label_set_text(label, txt.c_str());
    return G_SOURCE_REMOVE;
}

// ===================== SYS MONITOR =====================
struct SysWidgets { GtkWidget* cpu; GtkWidget* ram; GtkWidget* window; };
static SysWidgets* g_sw = nullptr;

static gboolean update_sysmon(gpointer user_data) {
    auto* sw = static_cast<SysWidgets*>(user_data);
    if ((sw->window && !gtk_widget_get_visible(sw->window)) || !sysui::settings().dock_sysmon) return G_SOURCE_CONTINUE;
    {
        std::ifstream f("/proc/stat");
        std::string line;
        std::getline(f, line);
        std::istringstream ss(line);
        std::string tag;
        ss >> tag;
        long vals[7] = {};
        for (int i = 0; i < 7; i++) ss >> vals[i];
        long idle  = vals[3] + vals[4];
        long total = 0;
        for (int i = 0; i < 7; i++) total += vals[i];
        long idle_delta  = idle  - last_idle;
        long total_delta = total - last_total;
        last_idle  = idle;
        last_total = total;
        if (total_delta > 0) {
            int pct = (int)(100.0 * (1.0 - (double)idle_delta / total_delta));
            gtk_label_set_text(GTK_LABEL(sw->cpu), (" ㅤ" + std::to_string(pct) + "%").c_str());
        }
    }
    {
        std::ifstream f("/proc/meminfo");
        long mem_total = 0, mem_avail = 0;
        std::string line;
        int found = 0;
        while (std::getline(f, line) && found < 2) {
            if (line.rfind("MemTotal:", 0) == 0) {
                std::istringstream ss(line); std::string k; ss >> k >> mem_total; found++;
            } else if (line.rfind("MemAvailable:", 0) == 0) {
                std::istringstream ss(line); std::string k; ss >> k >> mem_avail; found++;
            }
        }
        if (mem_total > 0) {
            int pct = (int)(100.0 * (mem_total - mem_avail) / mem_total);
            gtk_label_set_text(GTK_LABEL(sw->ram), (" ㅤ" + std::to_string(pct) + "%").c_str());
        }
    }
    return G_SOURCE_CONTINUE;
}

// ===================== АВТО-ПРИХОВУВАННЯ =====================
static std::atomic<int> cursor_x{0};
static std::atomic<int> cursor_y{0};

// Раніше тут кожні 150 мс робився popen("hyprctl cursorpos") = fork+exec двох процесів
// (~7 разів на секунду, постійно). Тепер — прямий запит у сокет Hyprland, без fork.
// Поки активне fullscreen-вікно, позиція курсора не потрібна — опитуємо рідше.
static void poll_cursor_thread() {
    while (true) {
        if (g_fullscreen || (sysui::settings().dock_reserve && !sysui::settings().dock_minimize_drag)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            continue;
        }
        std::string pos_raw = sysui::hypr_request("cursorpos");
        int cx = 0, cy = 0;
        if (sscanf(pos_raw.c_str(), "%d, %d", &cx, &cy) == 2) {
            cursor_x = cx;
            cursor_y = cy;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
    }
}

struct AutohideData { GtkWidget* revealer; GtkWidget* window; };

static gboolean check_autohide(gpointer user_data) {
    auto* d = static_cast<AutohideData*>(user_data);
    
    int cx = cursor_x;
    int cy = cursor_y;

    int width = 1920, height = 1080;
    get_monitor_size(width, height);

    int trigger_height    = 40;
    int dock_visible_area = 100 + mag_headroom();
    double center_start   = width  * 0.1;
    double center_end     = width  * 0.9;

    bool revealed = gtk_widget_get_visible(d->window);
    bool mouse_bottom = false;
    if (revealed) {
        mouse_bottom = (cy > height - dock_visible_area);
    } else {
        mouse_bottom = (cy >= height - trigger_height) && (cx > center_start) && (cx < center_end);
    }

    bool ignored = false;
    for (const auto& app : ALWAYS_VISIBLE_APPS) {
        if (g_active_class.find(app) != std::string::npos) { ignored = true; break; }
    }

    // Fullscreen перемагає все: ні whitelist, ні курсор знизу не витягують док поверх гри/відео.
    // «Док відсуває вікна» (dock_reserve): док завжди на місці, вікна закінчуються над ним.
    bool reserve = sysui::settings().dock_reserve;
    bool should_show = reserve || mouse_bottom || ignored || g_no_window || stash_is_open() || g_genie_force_dock || g_ap_is_open;
    // fullscreen: док не ховаємо (виїзд + в'їзд при швидкому гортанні столів давали дві копії доку),
    // а переносимо під вікна — fullscreen-вікно його накриває; видимість лишається, як була
    static int under = -1;
    if ((int)g_fullscreen != under) {
        under = g_fullscreen;
        gtk_layer_set_layer(GTK_WINDOW(d->window), g_fullscreen ? GTK_LAYER_SHELL_LAYER_BOTTOM : GTK_LAYER_SHELL_LAYER_TOP);
    }
    if (g_fullscreen) should_show = last_shown;

    // зарезервована смуга = висота самої панелі (без прозорого запасу зверху під збільшення іконок)
    static int last_zone = -1;
    int zone = 0;
    if (reserve && should_show) zone = dock_plate_h();
    // панель дій розкрита/анімується: плашка лише ПЕРЕКРИВАЄ вікна, резерв лишається як у спокої
    if (g_ap_busy && last_zone >= 0) zone = last_zone;
    if (zone != last_zone) { gtk_layer_set_exclusive_zone(GTK_WINDOW(d->window), zone); last_zone = zone; }
    dock_input_region();

    if (should_show != last_shown) {
        gtk_widget_set_visible(d->window, should_show);
        last_shown = should_show;
        if (should_show && g_sw) update_sysmon(g_sw);
    }

    // «Сховати на док»: вікно тягнуть мишею (рухається разом із курсором) і відпускають над доком
    // → застосунок лишається відкритим на прихованому столі special:mgos-dock. Wayland не дає доку
    // drop-подію для вікон, тому розпізнаємо сам жест: збіг зсувів вікна й курсора, потім зупинка над доком.
    static std::string drag_addr; static int last_wx = INT_MIN, last_wy = 0, last_cx = 0, last_cy = 0, still = 0;
    static bool following = false;
    int dw = gtk_widget_get_width(d->window), dh = dock_plate_h();
    bool over_dock = should_show && dh > 0 && cy >= height - dh && cx >= (width - dw) / 2 && cx <= (width + dw) / 2;
    bool near_bottom = cy >= height - 250;   // стежимо заздалегідь: док з'являється лише біля самого низу
    if (g_get_monotonic_time() < g_no_drag_until) { following = false; last_wx = INT_MIN; }
    else if (sysui::settings().dock_minimize_drag && (near_bottom || following)) {
        json aw;
        try { aw = json::parse(sysui::hypr_request("j/activewindow")); } catch (...) {}
        std::string addr = aw.value("address", "");
        if (!addr.empty() && aw.contains("at") && aw["at"].is_array() && aw.value("fullscreen", 0) == 0) {
            int wx = aw["at"][0].get<int>(), wy = aw["at"][1].get<int>();
            if (addr == drag_addr && last_wx != INT_MIN) {
                int dwx = wx - last_wx, dwy = wy - last_wy, dcx = cx - last_cx, dcy = cy - last_cy;
                bool moved = std::abs(dwx) + std::abs(dwy) > 2;
                if (moved && std::abs(dwx - dcx) < 40 && std::abs(dwy - dcy) < 40) { following = true; still = 0; }
                else if (moved) { following = false; still = 0; }          // рух не від миші (клавіші, анімація)
                else if (following && over_dock && ++still >= 2) {          // ~300 мс нерухомо над доком — відпустили
                    stash_window(addr);
                    following = false; still = 0;
                }
            }
            drag_addr = addr; last_wx = wx; last_wy = wy;
        }
        if (!near_bottom && !following) last_wx = INT_MIN;
    } else { following = false; last_wx = INT_MIN; }
    last_cx = cx; last_cy = cy;

    static int cur_ms = 150;
    int want_ms = (g_fullscreen || (reserve && !near_bottom && !following) || (should_show && over_dock && !following)) ? 500 : 150;
    if (want_ms != cur_ms) {
        cur_ms = want_ms;
        g_timeout_add(cur_ms, check_autohide, d);
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

// ===================== CSS =====================

static const char* CSS_BASE = R"(
* { font-family: "JetBrainsMono Nerd Font", sans-serif; }

window, window.background {
    background-color: transparent;
    background: none;
    box-shadow: none;
}

.dock-wrapper {
    border-radius: 22px;
    padding: 6px 10px; 
    margin-bottom: 8px; 
    border-width: 2px;
    border-style: solid;
    transition: background-color 0.6s cubic-bezier(0.25, 0.1, 0.25, 1),
                border-color 0.6s cubic-bezier(0.25, 0.1, 0.25, 1),
                box-shadow 0.6s cubic-bezier(0.25, 0.1, 0.25, 1);
}

.dock-item {
    background: transparent;
    border: none;
    border-radius: 14px;
    padding: 3px 5px;        
    margin: 0 3px;
    transition: background-color 0.25s cubic-bezier(0.25, 0.1, 0.25, 1),
                transform 0.25s cubic-bezier(0.34, 1.56, 0.64, 1);
}

.dock-item:hover {
    background-color: rgba(255, 255, 255, 0.05);
}

.dock-item:active {
    transform: scale(0.92);
}

.mac-dot {
    min-height: 5px;
    min-width: 5px;
    min-height: 5px;
    min-width: 5px;
    background-color: transparent;
    border-radius: 100%;
    margin-top: 2px;
    margin-bottom: 2px;
    transition: background-color 0.3s cubic-bezier(0.25, 0.1, 0.25, 1),
                box-shadow 0.3s cubic-bezier(0.25, 0.1, 0.25, 1);
}

.dock-item image, .dock-item picture { filter: grayscale(0%) opacity(100%); transition: filter 0.35s ease; }
.dock-item.minimized image, .dock-item.minimized picture { filter: grayscale(100%) opacity(55%) brightness(90%); }
/* 3D як у macOS: тінь іде по альфі самої іконки (drop-shadow), а не по кнопці.
   picture — іконки з файлу (GtkPicture), раніше селектор їх пропускав → без тіні.
   Блік — 1px зверху по контуру, тінь — щільна контактна + м'яка ширша нижче. */
window.fx3d .dock-item image, window.fx3d .dock-item picture { filter: drop-shadow(0 -1px 0 rgba(255,255,255,0.22)) drop-shadow(0 1px 1px rgba(0,0,0,0.55)) drop-shadow(0 4px 4px rgba(0,0,0,0.50)); }
window.fx3d .dock-item.minimized image, window.fx3d .dock-item.minimized picture { filter: grayscale(100%) opacity(55%) brightness(90%) drop-shadow(0 1px 1px rgba(0,0,0,0.35)) drop-shadow(0 4px 4px rgba(0,0,0,0.25)); }
.stash-btn { padding: 0 6px; }
.stash-glyph { font-family: "JetBrainsMono Nerd Font"; font-size: 22px; opacity: 0.85; }
#dock-stash { background: transparent; }
.stash-area { background: transparent; }
.stash-add, .stash-add label, .stash-tile, .stash-tile label, .stash-label, .stash-pop, .stash-pop * { font-family: "SF Pro Display", "Inter", sans-serif; }
.stash-add { border-radius: 14px; padding: 5px 16px; background: rgba(255,255,255,0.16); color: #ffffff; border: 1px solid rgba(255,255,255,0.18);
             font-weight: 600; box-shadow: 0 6px 20px rgba(0,0,0,0.25); }
.stash-add:hover { background: rgba(255,255,255,0.26); }
.stash-tile { border-radius: 18px; padding: 8px 4px; transition: background 150ms ease; }
.stash-tile:hover { background: rgba(255,255,255,0.12); }
.stash-tile.dragging { background: rgba(255,255,255,0.18); }
.stash-thumb { border-radius: 8px; }
.stash-label { font-size: 12px; font-weight: 600; color: #ffffff; text-shadow: 0 1px 4px rgba(0,0,0,0.8); }
.card-title { padding: 0 4px; }
.card-title label { font-size: 13px; font-weight: 600; color: #ffffff; text-shadow: 0 1px 4px rgba(0,0,0,0.8); }
.card-hit { background: transparent; border: 2px solid transparent; transition: background 150ms ease, border-color 150ms ease; }
.card-hit:hover { background: rgba(255,255,255,0.06); border-color: rgba(255,255,255,0.35); }
button.card-btn { border-radius: 16px; padding: 6px 18px; background: rgba(255,255,255,0.16); color: #ffffff;
             border: 1px solid rgba(255,255,255,0.18); font-weight: 600; box-shadow: 0 6px 20px rgba(0,0,0,0.25); }
button.card-btn:hover { background: rgba(255,255,255,0.28); }
.card-empty { font-family: "SF Pro Display", "Inter", sans-serif; }
.card-title { padding: 0 4px; }
.card-title label { font-size: 13px; font-weight: 600; color: #ffffff; text-shadow: 0 1px 4px rgba(0,0,0,0.8); }
button.card-btn { border-radius: 16px; padding: 6px 18px; background: rgba(255,255,255,0.16); color: #ffffff;
             border: 1px solid rgba(255,255,255,0.18); font-weight: 600; box-shadow: 0 6px 20px rgba(0,0,0,0.25); }
button.card-btn:hover { background: rgba(255,255,255,0.28); }
.card-empty { font-size: 15px; font-weight: 600; color: rgba(255,255,255,0.75); text-shadow: 0 1px 4px rgba(0,0,0,0.8); }
.running .mac-dot {
    background-color: rgba(255, 255, 255, 0.5);
}
.win-count { font-size: 10px; font-weight: 700; color: rgba(255,255,255,0.6); margin: 0; min-height: 9px; }
.active .win-count { color: $ACCENT; }
.win-row { padding: 6px 10px; border-radius: 12px; background: transparent; border: none; font-size: 13px; }
.win-row:hover { background: rgba(255,255,255,0.14); }

.active .mac-dot {
    background-color: $ACCENT;
    box-shadow: 0 0 5px $ACCENT_A30;
}

.dock-separator {
    border-radius: 2px;
    min-width: 2px;
    margin: 8px 6px;
}

.sys-monitor {
    border-radius: 12px;
    padding: 2px 8px;       
    margin: 0 3px;
}

.sys-text {
    font-size: 14px;        
    font-weight: 800;
    margin-right: 6px;
    transition: color 0.6s cubic-bezier(0.25, 0.1, 0.25, 1);
}

.ws-label {
    font-size: 14px;
    font-weight: 700;
    padding: 1px 6px;
    transition: color 0.6s cubic-bezier(0.25, 0.1, 0.25, 1);
}

window.magnify .dock-item:hover { background-color: transparent; }
.file-thumb { border-radius: 8px; }

.recent { opacity: 0.5; transition: opacity 0.25s cubic-bezier(0.25, 0.1, 0.25, 1); }
.recent:hover { opacity: 1.0; }

scrollbar, scrollbar slider {
    min-width: 0px;
    min-height: 0px;
    background: transparent;
}
)";

static std::string CSS_DARK_TEMPLATE = R"(
.dock-wrapper { background-color: $DOCK_BG; border-color: $DOCK_BORDER; border-width: $DOCK_BW; box-shadow: none; }
.dock-separator { background: rgba(255,255,255,0.20); }
.sys-monitor { background: transparent; }
.sys-text { color: $ACCENT; }
.ws-label { color: $ACCENT; }
)";

static std::string CSS_LIGHT_TEMPLATE = R"(
window.light-theme .dock-wrapper { background-color: $DOCK_BG_LIGHT; border-color: $DOCK_BORDER_LIGHT; border-width: $DOCK_BW; box-shadow: none; }
window.light-theme .dock-separator { background: rgba(0,0,0,0.15); }
window.light-theme .sys-monitor { background: transparent; }
window.light-theme .sys-text { color: $ACCENT_LIGHT; }
window.light-theme .ws-label { color: $ACCENT_LIGHT; }
window.light-theme .active .mac-dot { background-color: $ACCENT_LIGHT; box-shadow: 0 0 5px $ACCENT_LIGHT_A30; }
)";

// ===================== PYWAL / ТЕМА =====================
struct WalColors {
    std::string color1  = "#9929CF"; 
    std::string color2  = "#C86FA3";
    std::string color5  = "#9929CF"; 
    std::string foreground = "#e0e0e0";
    std::string background = "#0a0a21";
};

static WalColors g_wal;

static std::string parse_css_var(const std::string& line, const std::string& var_name) {
    auto pos = line.find(var_name + ":");
    if (pos == std::string::npos) return "";
    auto start = line.find('#', pos);
    if (start == std::string::npos) {
        start = line.find("rgb", pos);
        if (start == std::string::npos) return "";
        auto end = line.find(';', start);
        if (end == std::string::npos) end = line.size();
        std::string val = line.substr(start, end - start);
        while (!val.empty() && (val.back() == ' ' || val.back() == ';')) val.pop_back();
        return val;
    }
    auto end = line.find(';', start);
    if (end == std::string::npos) end = line.size();
    std::string hex = line.substr(start, end - start);
    while (!hex.empty() && (hex.back() == ' ' || hex.back() == ';' || hex.back() == '\r')) hex.pop_back();
    return hex;
}

static void reload_wal_colors() {
    const char* home = getenv("HOME");
    if (!home) return;
    std::string path = std::string(home) + "/.cache/wal/colors.css";
    std::ifstream f(path);
    if (!f.is_open()) return;

    std::string line;
    while (std::getline(f, line)) {
        auto try_var = [&](const std::string& name) { return parse_css_var(line, name); };
        std::string v;
        if (!(v = try_var("--color1")).empty())      g_wal.color1 = v;
        if (!(v = try_var("--color2")).empty())      g_wal.color2 = v;
        if (!(v = try_var("--color5")).empty())      g_wal.color5 = v;
        if (!(v = try_var("--foreground")).empty())  g_wal.foreground = v;
        if (!(v = try_var("--background")).empty())  g_wal.background = v;
    }
}

static std::string hex_to_rgba(const std::string& hex, const std::string& alpha) {
    if (hex.size() < 7 || hex[0] != '#') return "rgba(0,0,0,0)";
    int r = 0, g = 0, b = 0;
    try {
        r = std::stoi(hex.substr(1,2), nullptr, 16);
        g = std::stoi(hex.substr(3,2), nullptr, 16);
        b = std::stoi(hex.substr(5,2), nullptr, 16);
    } catch (...) {}
    return "rgba(" + std::to_string(r) + "," + std::to_string(g) + "," + std::to_string(b) + "," + alpha + ")";
}

static std::string darken_for_contrast(const std::string& hex) {
    if (hex.size() < 7 || hex[0] != '#') return hex;
    int r = std::stoi(hex.substr(1,2), nullptr, 16);
    int g = std::stoi(hex.substr(3,2), nullptr, 16);
    int b = std::stoi(hex.substr(5,2), nullptr, 16);

    double luma = (0.299 * r + 0.587 * g + 0.114 * b) / 255.0;
    double factor = luma > 0.6 ? 0.55 : (luma > 0.4 ? 0.7 : 0.85);

    r = std::clamp((int)std::lround(r * factor), 0, 255);
    g = std::clamp((int)std::lround(g * factor), 0, 255);
    b = std::clamp((int)std::lround(b * factor), 0, 255);

    char buf[8];
    snprintf(buf, sizeof(buf), "#%02x%02x%02x", r, g, b);
    return std::string(buf);
}

static std::string build_themed_css() {
    reload_wal_colors();
    std::string accent     = sysui::accent();   // єдиний акцент для всіх модулів
    std::string accent_a30 = hex_to_rgba(accent, "0.30");

    std::string accent_light       = sysui::accent_for_light(accent);
    std::string accent_light_a30   = hex_to_rgba(accent_light, "0.30");

    auto fill = [&](std::string tmpl) -> std::string {
        auto replace_all = [](std::string s, const std::string& from, const std::string& to) {
            size_t pos = 0;
            while ((pos = s.find(from, pos)) != std::string::npos) {
                s.replace(pos, from.size(), to);
                pos += to.size();
            }
            return s;
        };
        const auto& st = sysui::settings();
        double bo = st.dock_border_opacity / 100.0, op = st.dock_opacity / 100.0;
        tmpl = replace_all(tmpl, "$DOCK_BG_LIGHT", sysui::rgba("#ffffff", std::min(1.0, op * 0.9)));
        // "subtle" — тонкий напівпрозорий контур як у топбару та Control Center; "accent" — товста акцентна рамка
        bool subtle = st.dock_border_style != "accent";
        tmpl = replace_all(tmpl, "$DOCK_BORDER_LIGHT", subtle ? sysui::rgba("#000000", 0.10 * bo) : sysui::rgba(accent_light, bo));
        tmpl = replace_all(tmpl, "$DOCK_BG", sysui::rgba("#1e1e1e", op));
        tmpl = replace_all(tmpl, "$DOCK_BORDER", subtle ? sysui::rgba("#ffffff", 0.10 * bo) : sysui::rgba(accent, bo));
        tmpl = replace_all(tmpl, "$DOCK_BW", !st.dock_border ? "0px" : (subtle ? "1px" : "2px"));
        tmpl = replace_all(tmpl, "$ACCENT_LIGHT_A30", accent_light_a30);
        tmpl = replace_all(tmpl, "$ACCENT_LIGHT",      accent_light);
        tmpl = replace_all(tmpl, "$ACCENT_A30", accent_a30);
        tmpl = replace_all(tmpl, "$ACCENT",     accent);
        return tmpl;
    };

    return fill(std::string(CSS_BASE)) + fill(CSS_DARK_TEMPLATE) + fill(CSS_LIGHT_TEMPLATE);
}

static GtkCssProvider* g_css_provider = nullptr;
static GtkWidget* g_ws_label = nullptr;
static GtkWidget* g_window       = nullptr;  

static void apply_css() {
    std::string css = build_themed_css();
    gtk_css_provider_load_from_string(g_css_provider, css.c_str());
}

static time_t file_mtime(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0 ? st.st_mtime : 0;
}

// ===================== ЗМІНА ТЕМИ =====================
struct ThemeWatchData { GtkWidget* window; };

static gboolean check_theme(gpointer user_data) {
    auto* d = static_cast<ThemeWatchData*>(user_data);
    // Раніше: popen("gsettings get ...") кожні 2 с. Тепер читаємо GSettings напряму (без fork).
    std::string scheme = sysui::color_scheme();

    bool is_light = (scheme != "prefer-dark");
    static bool last_light = false;
    static bool first_run  = true;

    if (first_run || is_light != last_light) {
        if (is_light) gtk_widget_add_css_class(d->window, "light-theme");
        else gtk_widget_remove_css_class(d->window, "light-theme");
        last_light = is_light;
        first_run  = false;
    }

    static time_t settings_mtime = -1;
    std::string settings_path = std::string(getenv("HOME")) + "/.config/megumin-os/settings.json";
    time_t sm = file_mtime(settings_path);
    if (sm == settings_mtime) return G_SOURCE_CONTINUE;  // settings.json не змінювався
    settings_mtime = sm;

    try {
        std::ifstream f(settings_path);
        if (f.good()) {
            json s;
            f >> s;
            if (s.contains("dock_whitelist") && s["dock_whitelist"].is_string()) {
                std::string w_str = s["dock_whitelist"].get<std::string>();
                std::vector<std::string> new_whitelist;
                size_t pos = 0;
                while ((pos = w_str.find(',')) != std::string::npos) {
                    std::string app = w_str.substr(0, pos);
                    app.erase(0, app.find_first_not_of(" \t\r\n"));
                    app.erase(app.find_last_not_of(" \t\r\n") + 1);
                    if (!app.empty()) new_whitelist.push_back(to_lower(app));
                    w_str.erase(0, pos + 1);
                }
                w_str.erase(0, w_str.find_first_not_of(" \t\r\n"));
                w_str.erase(w_str.find_last_not_of(" \t\r\n") + 1);
                if (!w_str.empty()) new_whitelist.push_back(to_lower(w_str));
                
                if (!new_whitelist.empty()) ALWAYS_VISIBLE_APPS = new_whitelist;
            }
        }
    } catch (...) {}

    return G_SOURCE_CONTINUE;
}

// Раніше CSS повністю перебудовувався і перепарсювався КОЖНІ 2 секунди (+ запис у /tmp),
// що постійно роздувало heap GTK. Тепер — лише коли colors.css реально змінився.
static GtkWidget* g_outer = nullptr;
static gboolean update_dock(gpointer user_data);
static void files_schedule();

// Тема pywal або settings.json змінились → застосовуємо наживо.
static gboolean reload_wal_timer(gpointer) {
    static long long last = -1;
    long long st = sysui::theme_stamp();
    if (st == last) return G_SOURCE_CONTINUE;
    last = st;
    apply_css();
    files_schedule();
    if (g_outer) gtk_widget_set_margin_top(g_outer, mag_headroom());
    if (g_window) {
        if (mag_max() > 1.0) gtk_widget_add_css_class(g_window, "magnify");
        else gtk_widget_remove_css_class(g_window, "magnify");
        if (sysui::settings().dock_fx3d) gtk_widget_add_css_class(g_window, "fx3d");
        else gtk_widget_remove_css_class(g_window, "fx3d");
    }
    if (g_sys_box) {
        bool on = sysui::settings().dock_sysmon;
        gtk_widget_set_visible(g_sys_box, on); gtk_widget_set_visible(g_sys_sep, on);
    }
    if (g_dock_state) update_dock(g_dock_state);   // «недавні програми» вмикаються/вимикаються наживо
    int want = sysui::settings().dock_icon_size;
    if (want != g_icon_size) {
        // Розмір іконок змінився — перебудовуємо всі елементи доку
        g_icon_size = want;
        if (g_dock_state) {
            for (auto& [cls, w] : g_dock_state->current_items) gtk_box_remove(GTK_BOX(g_dock_state->dock_box), w);
            g_dock_state->current_items.clear();
            g_dock_state->last_recent_sig = "\x01";
            update_dock(g_dock_state);
        }
    }
    return G_SOURCE_CONTINUE;
}

static GtkWidget* make_sep() {
    GtkWidget* s = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(s, "dock-separator");
    gtk_widget_set_size_request(s, 2, -1);
    gtk_widget_set_valign(s, GTK_ALIGN_FILL);
    return s;
}

// ===================== СКРОЛ ДОКБАРУ КОЛЕСОМ МИШІ =====================
static gboolean on_dock_scroll(GtkEventControllerScroll*, double dx, double dy, gpointer user_data) {
    GtkScrolledWindow* scrolled = GTK_SCROLLED_WINDOW(user_data);
    GtkAdjustment* hadj = gtk_scrolled_window_get_hadjustment(scrolled);
    if (!hadj) return FALSE;

    double delta = std::fabs(dy) > std::fabs(dx) ? dy : dx;
    if (delta == 0.0) return FALSE;

    const double SCROLL_STEP = 60.0;
    double lower = gtk_adjustment_get_lower(hadj);
    double upper = gtk_adjustment_get_upper(hadj) - gtk_adjustment_get_page_size(hadj);
    double new_value = gtk_adjustment_get_value(hadj) + delta * SCROLL_STEP;
    new_value = std::max(lower, std::min(new_value, upper));
    gtk_adjustment_set_value(hadj, new_value);

    return TRUE;
}

// ===================== НЕДАВНІ ФАЙЛИ (завантаження / скопійовані) =====================
// Біля індикатора воркспейсу — останні завантажені або скопійовані файли.
//  ЛКМ — відкрити, СКМ — показати в теці, перетягування — кинути файл у будь-яку програму.
// Оновлення без опитування: GFileMonitor стежить за ~/Downloads і базою cliphist.
static GtkWidget* g_files_box = nullptr;
static GtkWidget* g_files_sep = nullptr;
static guint g_files_pending = 0;
static GFileMonitor* g_dl_monitor = nullptr;
static GFileMonitor* g_clip_monitor = nullptr;

struct RecentFile { std::string path; gint64 t; bool copied; };

static std::string downloads_dir() {
    const char* d = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
    std::string home = sysui::home();
    // Без налаштованих XDG-тек GLib повертає домашню теку — тоді беремо ~/Downloads
    if (!d || home == d || std::string(d) == home + "/") return home + "/Downloads";
    return d;
}

static bool is_image_ext(const std::string& p) {
    std::string e = to_lower(p.substr(p.find_last_of('.') + 1));
    return e == "png" || e == "jpg" || e == "jpeg" || e == "webp" || e == "gif" || e == "bmp";
}

static GtkWidget* file_icon(const std::string& path, int size) {
    GtkWidget* img = gtk_image_new();
    gtk_image_set_pixel_size(GTK_IMAGE(img), size);
    int px = size * 2;   // запас на HiDPI
    GdkTexture* t = nullptr;
    if (is_image_ext(path)) t = sysui::load_texture_cover(path.c_str(), px, px);
    if (!t) {
        // мініатюра з кешу freedesktop (є для відео/PDF, які вже показував файловий менеджер)
        gchar* uri = g_filename_to_uri(path.c_str(), nullptr, nullptr);
        if (uri) {
            gchar* md5 = g_compute_checksum_for_string(G_CHECKSUM_MD5, uri, -1);
            for (const char* sz : {"large", "normal"}) {
                std::string th = sysui::home() + "/.cache/thumbnails/" + sz + "/" + md5 + ".png";
                if (access(th.c_str(), R_OK) == 0) { t = sysui::load_texture_cover(th.c_str(), px, px); if (t) break; }
            }
            g_free(md5);
            g_free(uri);
        }
    }
    if (t) { gtk_image_set_from_paintable(GTK_IMAGE(img), GDK_PAINTABLE(t)); g_object_unref(t); gtk_widget_add_css_class(img, "file-thumb"); gtk_widget_set_overflow(img, GTK_OVERFLOW_HIDDEN); }
    else {
        GFile* f = g_file_new_for_path(path.c_str());
        GFileInfo* info = g_file_query_info(f, G_FILE_ATTRIBUTE_STANDARD_ICON, G_FILE_QUERY_INFO_NONE, nullptr, nullptr);
        if (info && g_file_info_get_icon(info)) gtk_image_set_from_gicon(GTK_IMAGE(img), g_file_info_get_icon(info));
        else gtk_image_set_from_icon_name(GTK_IMAGE(img), "text-x-generic");
        if (info) g_object_unref(info);
        g_object_unref(f);
    }
    gtk_widget_add_css_class(img, "dock-icon");
    return img;
}

static std::string ago(gint64 t) {
    gint64 d = (gint64)time(nullptr) - t;
    if (d < 60) return "щойно";
    if (d < 3600) return std::to_string(d / 60) + " хв тому";
    if (d < 86400) return std::to_string(d / 3600) + " год тому";
    return std::to_string(d / 86400) + " дн тому";
}

static void files_render(std::vector<RecentFile> files) {
    if (!g_files_box) return;
    while (GtkWidget* c = gtk_widget_get_first_child(g_files_box)) gtk_box_remove(GTK_BOX(g_files_box), c);
    for (auto& f : files) {
        GtkWidget* btn = gtk_button_new();
        gtk_widget_add_css_class(btn, "dock-item");
        gtk_widget_add_css_class(btn, "file-item");
        mag_attach(btn);
        GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        gtk_widget_set_valign(vbox, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(vbox), file_icon(f.path, g_icon_size));
        GtkWidget* dot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);   // та сама висота, що й у програм
        gtk_widget_add_css_class(dot, "mac-dot");
        gtk_widget_set_halign(dot, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(vbox), dot);
        gtk_button_set_child(GTK_BUTTON(btn), vbox);
        std::string name = f.path.substr(f.path.find_last_of('/') + 1);
        std::string tip = name + "\n" + (f.copied ? "Скопійовано" : "Завантажено · " + ago(f.t)) + "\nЛКМ — відкрити · СКМ — показати в теці · можна перетягнути";
        gtk_widget_set_tooltip_text(btn, tip.c_str());
        gtk_widget_set_cursor_from_name(btn, "pointer");
        g_object_set_data_full(G_OBJECT(btn), "path", g_strdup(f.path.c_str()), g_free);

        g_signal_connect(btn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer) {
            gchar* uri = g_filename_to_uri((const char*)g_object_get_data(G_OBJECT(b), "path"), nullptr, nullptr);
            if (uri) { g_app_info_launch_default_for_uri_async(uri, nullptr, nullptr, nullptr, nullptr); g_free(uri); }
        }), nullptr);
        GtkGesture* mid = gtk_gesture_click_new();
        gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(mid), 2);
        g_signal_connect(mid, "released", G_CALLBACK(+[](GtkGestureClick*, int, double, double, gpointer b) {
            const char* p = (const char*)g_object_get_data(G_OBJECT(b), "path");
            GSubprocess* sp = g_subprocess_new(G_SUBPROCESS_FLAGS_NONE, nullptr, "nautilus", "--select", p, nullptr);
            if (sp) g_object_unref(sp);
        }), btn);
        gtk_widget_add_controller(btn, GTK_EVENT_CONTROLLER(mid));
        // Перетягування файлу в іншу програму (браузер, Telegram, термінал…)
        GtkDragSource* drag = gtk_drag_source_new();
        g_signal_connect(drag, "prepare", G_CALLBACK(+[](GtkDragSource*, double, double, gpointer b) -> GdkContentProvider* {
            GFile* f = g_file_new_for_path((const char*)g_object_get_data(G_OBJECT(b), "path"));
            GSList* l = g_slist_append(nullptr, f);
            GdkFileList* fl = gdk_file_list_new_from_list(l);
            GdkContentProvider* cp = gdk_content_provider_new_typed(GDK_TYPE_FILE_LIST, fl);
            g_slist_free(l);
            g_object_unref(f);
            return cp;
        }), btn);
        gtk_widget_add_controller(btn, GTK_EVENT_CONTROLLER(drag));
        gtk_box_append(GTK_BOX(g_files_box), btn);
    }
    bool any = !files.empty();
    gtk_widget_set_visible(g_files_box, any);
    gtk_widget_set_visible(g_files_sep, any);
    sysui::trim();
}

static std::vector<RecentFile> scan_downloads() {
    std::vector<RecentFile> r;
    const auto& st = sysui::settings();
    std::string dir = downloads_dir();
    DIR* d = opendir(dir.c_str());
    if (!d) return r;
    gint64 now = time(nullptr), limit = (gint64)st.dock_files_days * 86400;
    struct dirent* e;
    while ((e = readdir(d)) != nullptr) {
        std::string n = e->d_name;
        if (n.empty() || n[0] == '.') continue;
        std::string ln = to_lower(n);
        // недокачані файли браузерів
        if (ln.size() > 5 && (ln.rfind(".part") == ln.size() - 5 || ln.rfind(".crdownload") == ln.size() - 11 ||
                              ln.rfind(".tmp") == ln.size() - 4 || ln.rfind(".download") == ln.size() - 9)) continue;
        std::string p = dir + "/" + n;
        struct stat sb;
        if (stat(p.c_str(), &sb) != 0) continue;
        if (now - sb.st_mtime > limit) continue;
        r.push_back({p, (gint64)sb.st_mtime, false});
    }
    closedir(d);
    return r;
}

static void files_refresh_now() {
    const auto& st = sysui::settings();
    if (!g_files_box) return;
    if (!st.dock_files) { files_render({}); return; }
    std::vector<RecentFile> dl;
    if (st.dock_files_source != "clipboard") dl = scan_downloads();
    if (st.dock_files_source == "downloads") {
        std::sort(dl.begin(), dl.end(), [](auto& a, auto& b) { return a.t > b.t; });
        if ((int)dl.size() > st.dock_files_count) dl.resize(st.dock_files_count);
        files_render(dl);
        return;
    }
    // Скопійовані файли — з історії cliphist (асинхронно, без блокування доку)
    auto* carry = new std::vector<RecentFile>(std::move(dl));
    GSubprocess* sp = g_subprocess_new((GSubprocessFlags)(G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE), nullptr,
                                       "sh", "-c", "cliphist list 2>/dev/null | head -n 60", nullptr);
    if (!sp) { files_render(*carry); delete carry; return; }
    g_subprocess_communicate_utf8_async(sp, nullptr, nullptr, [](GObject* src, GAsyncResult* res, gpointer d) {
        auto* files = static_cast<std::vector<RecentFile>*>(d);
        char* out = nullptr;
        g_subprocess_communicate_utf8_finish(G_SUBPROCESS(src), res, &out, nullptr, nullptr);
        g_object_unref(src);
        std::istringstream ss(out ? out : "");
        g_free(out);
        std::string line;
        gint64 now = time(nullptr);
        int idx = 0;
        while (std::getline(ss, line)) {
            auto tab = line.find('\t');
            if (tab == std::string::npos) continue;
            std::string v = line.substr(tab + 1);
            while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) v.pop_back();
            std::string path;
            if (v.rfind("file://", 0) == 0) {
                gchar* fn = g_filename_from_uri(v.substr(0, v.find_first_of(" \n")).c_str(), nullptr, nullptr);
                if (fn) { path = fn; g_free(fn); }
            }   // звичайний текст зі шляхом (скопійований з чату/терміналу) — не файл, пропускаємо
            if (path.empty() || access(path.c_str(), F_OK) != 0) continue;
            // cliphist іде від найновішого — даємо «свіжість» за порядком
            files->push_back({path, now + 1000 - idx++, true});
        }
        const auto& st = sysui::settings();
        std::sort(files->begin(), files->end(), [](auto& a, auto& b) { return a.t > b.t; });
        std::vector<RecentFile> uniq;
        std::set<std::string> seen;
        for (auto& f : *files) {
            if (seen.count(f.path)) continue;
            seen.insert(f.path);
            if (f.copied) f.t = now;
            uniq.push_back(f);
            if ((int)uniq.size() >= st.dock_files_count) break;
        }
        files_render(uniq);
        delete files;
    }, carry);
}

static void files_schedule() {
    if (g_files_pending) return;
    g_files_pending = g_timeout_add(600, [](gpointer) -> gboolean {
        g_files_pending = 0;
        files_refresh_now();
        return G_SOURCE_REMOVE;
    }, nullptr);
}

static void files_init() {
    auto on_change = +[](GFileMonitor*, GFile*, GFile*, GFileMonitorEvent, gpointer) { files_schedule(); };
    GFile* dl = g_file_new_for_path(downloads_dir().c_str());
    g_dl_monitor = g_file_monitor_directory(dl, G_FILE_MONITOR_WATCH_MOVES, nullptr, nullptr);
    if (g_dl_monitor) g_signal_connect(g_dl_monitor, "changed", G_CALLBACK(on_change), nullptr);
    g_object_unref(dl);
    GFile* db = g_file_new_for_path((sysui::home() + "/.cache/cliphist/db").c_str());
    g_clip_monitor = g_file_monitor_file(db, G_FILE_MONITOR_NONE, nullptr, nullptr);
    if (g_clip_monitor) g_signal_connect(g_clip_monitor, "changed", G_CALLBACK(on_change), nullptr);
    g_object_unref(db);
    // раз на хвилину — щоб «N хв тому» і ліміт днів були актуальні
    g_timeout_add_seconds(60, [](gpointer) -> gboolean { files_schedule(); return G_SOURCE_CONTINUE; }, nullptr);
    files_refresh_now();
}

// ===================== ACTIVATE =====================

// ===================== СХОВИЩЕ ДОКУ =====================
// Прихований стіл special:mgos-dock (повноекранне розмиття з вікнами, перетягнутими на док) +
// ЯРЛИКИ програм прямо на ньому. Ярлики — прозорий шар над столом, видимий лише коли стіл відкрито
// (подія Hyprland activespecial). Кліки ловлять тільки плитки й «+», решта екрана — до вікон.
// Плитки тягаються: «Сітка» (прилипають) або «Вільно» — Налаштування → Док. Відкрити: кнопка в доку / Super+A.
#include <gio/gdesktopappinfo.h>
#include <csignal>
#include <glib-unix.h>
#define GCB(...) ((GCallback)(__VA_ARGS__))   // як G_CALLBACK, але коми в лямбдах не ламають макрос
// Ярлики й файли «Робочого столу» на просторі вимкнено (лишились тільки сховані вікна програм).
// Код нижче збережено: STASH_SHORTCUTS 1 повертає плитки й «+ Ярлик».
#define STASH_SHORTCUTS 0

static GtkWidget *g_stash_win = nullptr, *g_stash_fixed = nullptr, *g_stash_add = nullptr;
static const int CELL = 112, TILE = 96, TOP_PAD = 70, SIDE_PAD = 40;
static bool g_stash_open = false;

static std::string stash_file() { return std::string(getenv("HOME") ? getenv("HOME") : "") + "/.config/megumin-os/dock_stash.json"; }
static json stash_load() {
    try { std::ifstream f(stash_file()); json j; f >> j; if (j.is_object()) { if (!j.contains("shortcuts")) j["shortcuts"] = json::array();
                                                                         if (!j.contains("pos")) j["pos"] = json::object(); return j; } } catch (...) {}
    return json{{"shortcuts", json::array()}, {"pos", json::object()}};
}
static void stash_save(const json& j) {
    std::string p = stash_file(), tmp = p + ".tmp";
    { std::ofstream f(tmp); f << j.dump(2); }
    rename(tmp.c_str(), p.c_str());
}
static bool stash_grid() { return sysui::settings().dock_stash_layout != "free"; }
static void stash_area(int& w, int& h) { w = 1920; h = 1080; get_monitor_size(w, h); }

static void stash_snap(double& x, double& y) {
    int W, H; stash_area(W, H);
    x = std::clamp(x, 0.0, (double)W - TILE); y = std::clamp(y, (double)TOP_PAD - 30, (double)H - TILE - 120);
    if (!stash_grid()) return;
    x = SIDE_PAD + std::round((x - SIDE_PAD) / CELL) * CELL;
    y = TOP_PAD + std::round((y - TOP_PAD) / CELL) * CELL;
    x = std::clamp(x, 0.0, (double)W - TILE); y = std::clamp(y, (double)TOP_PAD - 30, (double)H - TILE - 120);
}

// Кліки — лише по плитках і кнопці «+»; решта прозорого шару пропускає мишу до вікон столу
static void stash_input_region() {
    if (!g_stash_win || !gtk_widget_get_realized(g_stash_win)) return;
    GdkSurface* surf = gtk_native_get_surface(GTK_NATIVE(g_stash_win));
    if (!surf) return;
    cairo_region_t* reg = cairo_region_create();
    for (GtkWidget* c = gtk_widget_get_first_child(g_stash_fixed); c; c = gtk_widget_get_next_sibling(c)) {
        graphene_rect_t b;
        if (gtk_widget_compute_bounds(c, g_stash_win, &b)) {
            cairo_rectangle_int_t r = {(int)b.origin.x, (int)b.origin.y, (int)b.size.width, (int)b.size.height};
            cairo_region_union_rectangle(reg, &r);
        }
    }
    gdk_surface_set_input_region(surf, reg);
    cairo_region_destroy(reg);
}

static void stash_close_space() { sysui::hypr_request("dispatch togglespecialworkspace mgos-dock"); }

struct StashTile { std::string key, id, kind; double x = 0, y = 0, sx = 0, sy = 0; };   // kind: app | file
static void stash_rebuild();
static bool stash_is_open() { return g_stash_open; }

static void stash_open_tile(StashTile* t) {
    stash_close_space();
    if (t->kind == "app") {
        GDesktopAppInfo* a = g_desktop_app_info_new(t->id.c_str());
        if (!a) a = g_desktop_app_info_new_from_filename(t->id.c_str());     // .desktop з «Робочого столу»
        if (a) { g_app_info_launch(G_APP_INFO(a), nullptr, nullptr, nullptr); g_object_unref(a); }
    } else {
        char* uri = g_filename_to_uri(t->id.c_str(), nullptr, nullptr);
        if (uri) { g_app_info_launch_default_for_uri(uri, nullptr, nullptr); g_free(uri); }
    }
}

static GtkWidget* stash_tile(const std::string& key, const std::string& kind, const std::string& id, const std::string& icon,
                             GIcon* gicon, const std::string& title, double x, double y) {
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(box, "stash-tile");
    gtk_widget_set_size_request(box, TILE, TILE + 10);
    GtkWidget* img;
    if (gicon) { img = gtk_image_new_from_gicon(gicon); gtk_image_set_pixel_size(GTK_IMAGE(img), 56); gtk_widget_add_css_class(img, "dock-icon"); }
    else img = make_icon(icon, 56);
    if (!icon.empty() && icon[0] == '/' && kind == "file") gtk_widget_add_css_class(img, "stash-thumb");
    gtk_widget_set_halign(img, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(box), img);
    GtkWidget* lbl = gtk_label_new(title.c_str());
    gtk_label_set_ellipsize(GTK_LABEL(lbl), PANGO_ELLIPSIZE_MIDDLE);
    gtk_label_set_max_width_chars(GTK_LABEL(lbl), 12);
    gtk_widget_add_css_class(lbl, "stash-label");
    gtk_box_append(GTK_BOX(box), lbl);
    gtk_widget_set_tooltip_text(box, kind == "file" ? (title + " — з «Робочого столу», клік відкриває").c_str()
                                                    : (title + " — клік запускає, ПКМ прибирає ярлик").c_str());
    gtk_widget_set_cursor_from_name(box, "pointer");

    auto* t = new StashTile{key, id, kind, x, y};
    g_object_set_data_full(G_OBJECT(box), "tile", t, [](gpointer p) { delete (StashTile*)p; });

    GtkGesture* drag = gtk_gesture_drag_new();
    g_signal_connect(drag, "drag-begin", GCB(+[](GtkGestureDrag*, double, double, gpointer w) {
        auto* t = (StashTile*)g_object_get_data(G_OBJECT(w), "tile"); t->sx = t->x; t->sy = t->y;
        gtk_widget_add_css_class(GTK_WIDGET(w), "dragging");
        // під час перетягування плитка ловить мишу всюди
        if (GdkSurface* s = gtk_native_get_surface(GTK_NATIVE(g_stash_win))) gdk_surface_set_input_region(s, nullptr);
    }), box);
    g_signal_connect(drag, "drag-update", GCB(+[](GtkGestureDrag*, double dx, double dy, gpointer w) {
        auto* t = (StashTile*)g_object_get_data(G_OBJECT(w), "tile");
        int W, H; stash_area(W, H);
        t->x = std::clamp(t->sx + dx, 0.0, (double)W - TILE); t->y = std::clamp(t->sy + dy, 0.0, (double)H - TILE);
        gtk_fixed_move(GTK_FIXED(g_stash_fixed), GTK_WIDGET(w), t->x, t->y);
    }), box);
    g_signal_connect(drag, "drag-end", GCB(+[](GtkGestureDrag*, double dx, double dy, gpointer w) {
        auto* t = (StashTile*)g_object_get_data(G_OBJECT(w), "tile");
        gtk_widget_remove_css_class(GTK_WIDGET(w), "dragging");
        if (std::abs(dx) + std::abs(dy) < 5) {                     // це клік — запустити / відкрити
            t->x = t->sx; t->y = t->sy;
            stash_open_tile(t);
            stash_input_region();
            return;
        }
        stash_snap(t->x, t->y);
        gtk_fixed_move(GTK_FIXED(g_stash_fixed), GTK_WIDGET(w), t->x, t->y);
        json j = stash_load(); j["pos"][t->key] = {{"x", t->x}, {"y", t->y}}; stash_save(j);
        g_idle_add([](gpointer) -> gboolean { stash_input_region(); return G_SOURCE_REMOVE; }, nullptr);
    }), box);
    gtk_widget_add_controller(box, GTK_EVENT_CONTROLLER(drag));

    if (kind != "app" || key.rfind("app:", 0) != 0) return box;   // файли не прибираються ПКМ (не видаляємо чужі файли)
    GtkGesture* rc = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(rc), 3);
    g_signal_connect(rc, "released", GCB(+[](GtkGestureClick*, int, double, double, gpointer w) {
        auto* t = (StashTile*)g_object_get_data(G_OBJECT(w), "tile");
        json j = stash_load(); json keep = json::array();
        for (auto& sc : j["shortcuts"]) if (sc.value("id", "") != t->id) keep.push_back(sc);
        j["shortcuts"] = keep; j["pos"].erase(t->key); stash_save(j);
        g_idle_add([](gpointer) -> gboolean { stash_rebuild(); return G_SOURCE_REMOVE; }, nullptr);
    }), box);
    gtk_widget_add_controller(box, GTK_EVENT_CONTROLLER(rc));
    return box;
}

static void stash_rebuild() {
    if (!g_stash_fixed) return;
    for (GtkWidget* c = gtk_widget_get_first_child(g_stash_fixed); c;) {
        GtkWidget* n = gtk_widget_get_next_sibling(c);
        if (c != g_stash_add) gtk_fixed_remove(GTK_FIXED(g_stash_fixed), c);
        c = n;
    }
    int W, H; stash_area(W, H);
    gtk_fixed_move(GTK_FIXED(g_stash_fixed), g_stash_add, W / 2.0 - 60, 18);
    json j = stash_load();
    struct Item { std::string key, kind, id, icon, title; GIcon* gicon = nullptr; };
    std::vector<Item> items;
    for (auto& sc : j["shortcuts"])
        items.push_back({"app:" + sc.value("id", ""), "app", sc.value("id", ""), sc.value("icon", "application-x-executable"), sc.value("name", "")});
    // файли з теки «Робочий стіл» (XDG_DESKTOP_DIR)
    if (const char* dd = g_get_user_special_dir(G_USER_DIRECTORY_DESKTOP)) {
        GFile* dir = g_file_new_for_path(dd);
        if (GFileEnumerator* en = g_file_enumerate_children(dir, "standard::name,standard::display-name,standard::icon,standard::content-type,standard::is-hidden,standard::is-backup",
                                                            G_FILE_QUERY_INFO_NONE, nullptr, nullptr)) {
            std::vector<Item> files;
            while (GFileInfo* fi = g_file_enumerator_next_file(en, nullptr, nullptr)) {
                if (!g_file_info_get_is_hidden(fi) && !g_file_info_get_is_backup(fi)) {
                    std::string name = g_file_info_get_name(fi), path = std::string(dd) + "/" + name;
                    std::string ct = g_file_info_get_content_type(fi) ? g_file_info_get_content_type(fi) : "";
                    Item it{"file:" + name, "file", path, "", g_file_info_get_display_name(fi)};
                    if (name.size() > 8 && name.substr(name.size() - 8) == ".desktop") {           // ярлик на робочому столі
                        if (GDesktopAppInfo* a = g_desktop_app_info_new_from_filename(path.c_str())) {
                            it.kind = "app"; it.title = g_app_info_get_display_name(G_APP_INFO(a));
                            if (GIcon* gi = g_app_info_get_icon(G_APP_INFO(a))) it.gicon = (GIcon*)g_object_ref(gi);
                            g_object_unref(a);
                        }
                    } else if (ct.rfind("image/", 0) == 0) it.icon = path;                         // зображення — мініатюра
                    else if (GIcon* gi = g_file_info_get_icon(fi)) it.gicon = (GIcon*)g_object_ref(gi);
                    files.push_back(it);
                }
                g_object_unref(fi);
            }
            g_object_unref(en);
            std::sort(files.begin(), files.end(), [](const Item& a, const Item& b) { return g_utf8_collate(a.title.c_str(), b.title.c_str()) < 0; });
            items.insert(items.end(), files.begin(), files.end());
        }
        g_object_unref(dir);
    }
    std::vector<std::pair<double, double>> used;
    std::vector<std::tuple<Item, double, double, bool>> placed;
    for (auto& it : items) {
        const std::string& k = it.key;
        if (j["pos"].contains(k)) { double x = j["pos"][k].value("x", 0.0), y = j["pos"][k].value("y", 0.0); stash_snap(x, y);
                                    used.push_back({x, y}); placed.push_back({it, x, y, true}); }
        else placed.push_back({it, 0, 0, false});
    }
    for (auto& [it, x, y, has] : placed) {
        if (!has) {   // перша вільна клітинка зліва згори
            bool found = false;
            for (int r = 0; !found && TOP_PAD + r * CELL < H - 200; r++)
                for (int c = 0; !found && SIDE_PAD + c * CELL < W - TILE; c++) {
                    double cx = SIDE_PAD + c * CELL, cy = TOP_PAD + r * CELL; bool busy = false;
                    for (auto& u : used) if (std::abs(u.first - cx) < TILE * 0.7 && std::abs(u.second - cy) < TILE * 0.7) { busy = true; break; }
                    if (!busy) { x = cx; y = cy; found = true; }
                }
            used.push_back({x, y});
        }
        gtk_fixed_put(GTK_FIXED(g_stash_fixed), stash_tile(it.key, it.kind, it.id, it.icon, it.gicon, it.title, x, y), x, y);
        if (it.gicon) g_object_unref(it.gicon);
    }
    g_idle_add([](gpointer) -> gboolean { stash_input_region(); return G_SOURCE_REMOVE; }, nullptr);
}

static void stash_add_popover(GtkWidget* anchor) {
    // поки відкритий пошук — шар бере клавіатуру
    gtk_layer_set_keyboard_mode(GTK_WINDOW(g_stash_win), GTK_LAYER_SHELL_KEYBOARD_MODE_ON_DEMAND);
    if (GdkSurface* s = gtk_native_get_surface(GTK_NATIVE(g_stash_win))) gdk_surface_set_input_region(s, nullptr);
    GtkWidget* pop = gtk_popover_new();
    gtk_widget_set_parent(pop, anchor);
    gtk_widget_add_css_class(pop, "stash-pop");
    GtkWidget* v = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget* search = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(search), "Знайти програму…");
    GtkWidget* sc = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_size_request(sc, 300, 360);
    GtkWidget* list = gtk_list_box_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sc), list);
    gtk_box_append(GTK_BOX(v), search); gtk_box_append(GTK_BOX(v), sc);
    gtk_popover_set_child(GTK_POPOVER(pop), v);

    GList* apps = g_app_info_get_all();
    std::vector<GAppInfo*> sorted;
    for (GList* l = apps; l; l = l->next) if (g_app_info_should_show(G_APP_INFO(l->data))) sorted.push_back(G_APP_INFO(l->data));
    std::sort(sorted.begin(), sorted.end(), [](GAppInfo* a, GAppInfo* b) {
        return g_utf8_collate(g_app_info_get_display_name(a), g_app_info_get_display_name(b)) < 0; });
    for (GAppInfo* a : sorted) {
        const char* id = g_app_info_get_id(a); if (!id) continue;
        GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        GIcon* gi = g_app_info_get_icon(a);
        GtkWidget* img = gi ? gtk_image_new_from_gicon(gi) : gtk_image_new_from_icon_name("application-x-executable");
        gtk_image_set_pixel_size(GTK_IMAGE(img), 24);
        gtk_box_append(GTK_BOX(row), img);
        gtk_box_append(GTK_BOX(row), gtk_label_new(g_app_info_get_display_name(a)));
        GtkWidget* lr = gtk_list_box_row_new(); gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(lr), row);
        std::string icon_s = "application-x-executable";
        if (gi) { char* s = g_icon_to_string(gi); if (s) { icon_s = s; g_free(s); } }
        g_object_set_data_full(G_OBJECT(lr), "id", g_strdup(id), g_free);
        g_object_set_data_full(G_OBJECT(lr), "name", g_strdup(g_app_info_get_display_name(a)), g_free);
        g_object_set_data_full(G_OBJECT(lr), "icon", g_strdup(icon_s.c_str()), g_free);
        g_object_set_data_full(G_OBJECT(lr), "search", g_utf8_strdown(g_app_info_get_display_name(a), -1), g_free);
        gtk_list_box_append(GTK_LIST_BOX(list), lr);
    }
    g_list_free_full(apps, g_object_unref);

    gtk_list_box_set_filter_func(GTK_LIST_BOX(list), [](GtkListBoxRow* r, gpointer e) -> gboolean {
        const char* q = gtk_editable_get_text(GTK_EDITABLE(e));
        if (!q || !*q) return TRUE;
        char* ql = g_utf8_strdown(q, -1);
        bool ok = strstr((const char*)g_object_get_data(G_OBJECT(r), "search"), ql) != nullptr;
        g_free(ql); return ok;
    }, search, nullptr);
    g_signal_connect_swapped(search, "search-changed", G_CALLBACK(gtk_list_box_invalidate_filter), list);
    g_signal_connect(list, "row-activated", GCB(+[](GtkListBox*, GtkListBoxRow* r, gpointer pop) {
        json j = stash_load();
        std::string id = (const char*)g_object_get_data(G_OBJECT(r), "id");
        bool have = false;
        for (auto& sc : j["shortcuts"]) if (sc.value("id", "") == id) have = true;
        if (!have) {
            j["shortcuts"].push_back({{"id", id}, {"name", (const char*)g_object_get_data(G_OBJECT(r), "name")},
                                      {"icon", (const char*)g_object_get_data(G_OBJECT(r), "icon")}});
            stash_save(j);
        }
        gtk_popover_popdown(GTK_POPOVER(pop));
    }), pop);
    g_signal_connect(pop, "closed", GCB(+[](GtkPopover* p, gpointer) {
        gtk_layer_set_keyboard_mode(GTK_WINDOW(g_stash_win), GTK_LAYER_SHELL_KEYBOARD_MODE_NONE);
        stash_rebuild();
        // stash_rebuild() може вже знищити батька — тримаємо власне посилання й перевіряємо
        g_idle_add_full(G_PRIORITY_DEFAULT_IDLE, [](gpointer p) -> gboolean {
            if (gtk_widget_get_parent(GTK_WIDGET(p))) gtk_widget_unparent(GTK_WIDGET(p));
            return G_SOURCE_REMOVE;
        }, g_object_ref(p), g_object_unref);
    }), nullptr);
    gtk_popover_popup(GTK_POPOVER(pop));
    gtk_widget_grab_focus(search);
}

static void stash_ensure() {
    if (g_stash_win) return;
    if (const char* dd = g_get_user_special_dir(G_USER_DIRECTORY_DESKTOP)) {   // файли на столі змінились → оновити
        GFile* dir = g_file_new_for_path(dd);
        if (GFileMonitor* mon = g_file_monitor_directory(dir, G_FILE_MONITOR_WATCH_MOVES, nullptr, nullptr))
            g_signal_connect(mon, "changed", GCB(+[](GFileMonitor*, GFile*, GFile*, GFileMonitorEvent, gpointer) {
                static guint pend = 0;
                if (!g_stash_open || pend) return;
                pend = g_timeout_add(250, [](gpointer) -> gboolean { pend = 0; if (g_stash_open) stash_rebuild(); return G_SOURCE_REMOVE; }, nullptr);
            }), nullptr);
        g_object_unref(dir);
    }
    g_stash_win = gtk_window_new();
    gtk_widget_set_name(g_stash_win, "dock-stash");
    gtk_layer_init_for_window(GTK_WINDOW(g_stash_win));
    gtk_layer_set_namespace(GTK_WINDOW(g_stash_win), "dock_stash");
    gtk_layer_set_layer(GTK_WINDOW(g_stash_win), GTK_LAYER_SHELL_LAYER_TOP);   // над розмиттям столу
    for (auto e : {GTK_LAYER_SHELL_EDGE_TOP, GTK_LAYER_SHELL_EDGE_BOTTOM, GTK_LAYER_SHELL_EDGE_LEFT, GTK_LAYER_SHELL_EDGE_RIGHT})
        gtk_layer_set_anchor(GTK_WINDOW(g_stash_win), e, TRUE);
    gtk_layer_set_exclusive_zone(GTK_WINDOW(g_stash_win), -1);
    gtk_layer_set_keyboard_mode(GTK_WINDOW(g_stash_win), GTK_LAYER_SHELL_KEYBOARD_MODE_NONE);
    g_stash_fixed = gtk_fixed_new();
    gtk_widget_add_css_class(g_stash_fixed, "stash-area");
    g_stash_add = gtk_button_new_with_label("+  Ярлик");
    gtk_widget_add_css_class(g_stash_add, "stash-add");
    gtk_widget_set_tooltip_text(g_stash_add, "Додати ярлик програми в Сховище");
    g_signal_connect(g_stash_add, "clicked", GCB(+[](GtkButton* b, gpointer) { stash_add_popover(GTK_WIDGET(b)); }), nullptr);
    gtk_fixed_put(GTK_FIXED(g_stash_fixed), g_stash_add, 900, 18);
    gtk_window_set_child(GTK_WINDOW(g_stash_win), g_stash_fixed);
    g_signal_connect(g_stash_win, "map", GCB(+[](GtkWidget*, gpointer) {
        g_timeout_add(60, [](gpointer) -> gboolean { stash_input_region(); return G_SOURCE_REMOVE; }, nullptr);
    }), nullptr);
}

// Hyprland повідомив, який спеціальний стіл тепер видно → показуємо / ховаємо ярлики
static void stash_on_special(bool open) {
    g_stash_open = open;
    haptic::pattern(open ? "panel_open" : "panel_close");
    cards_on_special(open);
#if !STASH_SHORTCUTS
    return;   // без шару ярликів: лише «док завжди видно, поки простір відкритий»
#endif
    stash_ensure();
    if (open) { stash_rebuild(); gtk_widget_set_visible(g_stash_win, TRUE); }
    else gtk_widget_set_visible(g_stash_win, FALSE);
}

static void stash_toggle() { sysui::hypr_request("dispatch togglespecialworkspace mgos-dock"); }

// ---- Стискання схованих програм у zram ----
// Вікно переїхало в сховище (перетягування на док / Super+Q) → одразу після анімації, якщо воно все ще
// там і процес не має видимих вікон деінде, його анонімна пам'ять витісняється в zram (mgos-pageout,
// cap_sys_nice). Повернення вікна нічого не вимагає: сторінки підтягуються з zram самі.
static void stash_compress_later(const std::string& addr) {
    if (!sysui::settings().dock_stash_zram) return;
    if (access("/usr/local/bin/mgos-pageout", X_OK) != 0) return;   // не встановлено (mgos-zram setup)
    // одразу, щойно вікно доїхало в сховище (900 мс — дати анімації переходу закінчитись без ривка)
    g_timeout_add_full(G_PRIORITY_LOW, 900, [](gpointer d) -> gboolean {
        std::string a = *(std::string*)d;
        try {
            json cl = json::parse(sysui::hypr_request("j/clients"));
            int pid = -1;
            for (auto& c : cl) if (c.value("address", "") == a) {
                if (c.value("workspace", json::object()).value("name", "") != DOCK_STASH) return G_SOURCE_REMOVE;   // уже повернули
                pid = c.value("pid", -1);
            }
            if (pid <= 1) return G_SOURCE_REMOVE;
            for (auto& c : cl)   // той самий процес має вікна поза сховищем (kitty, Firefox) — не чіпаємо
                if (c.value("pid", -1) == pid && c.value("workspace", json::object()).value("name", "") != DOCK_STASH) return G_SOURCE_REMOVE;
            std::string cmd = "/usr/local/bin/mgos-pageout --tree " + std::to_string(pid);
            g_spawn_command_line_async(cmd.c_str(), nullptr);
        } catch (...) {}
        return G_SOURCE_REMOVE;
    }, new std::string(addr), [](gpointer d) { delete (std::string*)d; });
}
// ===================== ПРОСТІР: КАРТКИ ВІКОН (як «Недавні» в Android) =====================
// Сховані вікна (special:mgos-dock) стоять рядом однакових карток, над кожною — іконка й назва, під нею — кнопка
// «На робочий стіл». Клік по картці теж повертає вікно, клік по порожньому місцю закриває простір, колесо / два
// пальці гортають ряд, якщо картки не вміщаються. Hyprland не малює мініатюр прихованих вікон, тож картка — це саме
// вікно: робимо його плаваючим і зменшуємо. Справжню геометрію запам'ятовуємо, коли вікно йде в простір, і
// повертаємо, щойно воно звідти виходить (кнопкою, кліком у доці, жестом угору — будь-як).
//
// Розмір: усі картки однакові. Програми мають мінімальний розмір (Налаштування — 820×520), менше якого Hyprland
// їх не стискає; тому мінімум кожного вікна міряємо один раз, поки воно сховане (стиснути до 1×1 і прочитати),
// і картку беремо не меншою за найбільший мінімум.
//
// Підписи, рамки й кнопки малює окремий процес cards_osd (GPU): повноекранний шар на Cairo в доці з'їдав ~половину
// ядра на кожну появу простору — звідти лаги. Док лише рахує розкладку, рухає вікна і шле cards_osd JSON-рядки;
// той анімує шар тими ж кривими, що й Hyprland (параметри — з `hyprctl animations`, анімація Hyprland для шару
// вимкнена в animations.hl), з поправкою на момент показу кадру.

struct StashOrig { bool floating = false; int x = 0, y = 0, w = 0, h = 0, minw = 0, minh = 0; };
static std::map<std::string, StashOrig> g_card_orig;
static std::vector<std::string> g_card_order;
static bool g_cards_dirty = true;

static std::string cards_file() { return sysui::home() + "/.cache/megumin-os/stash_cards.json"; }
static void cards_save() {
    json j = {{"order", g_card_order}, {"orig", json::object()}};
    for (auto& [a, o] : g_card_orig) j["orig"][a] = {o.floating, o.x, o.y, o.w, o.h, o.minw, o.minh};
    std::string p = cards_file(), tmp = p + ".tmp";
    g_mkdir_with_parents((sysui::home() + "/.cache/megumin-os").c_str(), 0755);
    { std::ofstream f(tmp); f << j.dump(); }
    rename(tmp.c_str(), p.c_str());
}
static void cards_load() {
    try {
        std::ifstream f(cards_file()); json j; f >> j;
        const json order = j.value("order", json::array()), orig = j.value("orig", json::object());   // не тимчасові: items() по value(...) висить
        for (auto& a : order) g_card_order.push_back(a.get<std::string>());
        for (auto& [a, v] : orig.items()) {
            StashOrig o{v[0].get<bool>(), v[1].get<int>(), v[2].get<int>(), v[3].get<int>(), v[4].get<int>()};
            if (v.size() >= 7) { o.minw = v[5].get<int>(); o.minh = v[6].get<int>(); }
            g_card_orig[a] = o;
        }
    } catch (...) {}
}

static bool is_stash_client(const json& c) { return c.value("workspace", json::object()).value("name", "") == DOCK_STASH; }

// вікно щойно потрапило в простір → запам'ятати, яким воно було (ще до того, як стане карткою)
static void card_track(const json& c) {
    std::string a = c.value("address", "");
    if (a.empty()) return;
    if (!g_card_orig.count(a)) {
        StashOrig o; o.floating = c.value("floating", false);
        if (c.contains("at") && c.contains("size")) { o.x = c["at"][0]; o.y = c["at"][1]; o.w = c["size"][0]; o.h = c["size"][1]; }
        g_card_orig[a] = o;
        g_cards_dirty = true;
    }
    if (std::find(g_card_order.begin(), g_card_order.end(), a) == g_card_order.end()) { g_card_order.push_back(a); g_cards_dirty = true; }
}

// вікно вийшло з простору → повертаємо плаваючість і розмір, які були до нього
static void card_untrack(const std::string& a, bool restore) {
    auto it = g_card_orig.find(a);
    if (it != g_card_orig.end()) {
        const StashOrig& o = it->second;
        std::string w = ",address:" + a;
        if (restore) {
            if (!o.floating) sysui::hypr_request("dispatch settiled address:" + a);
            else if (o.w > 0 && o.h > 0)
                sysui::hypr_request("[[BATCH]]dispatch resizewindowpixel exact " + std::to_string(o.w) + " " + std::to_string(o.h) + w +
                                    ";dispatch movewindowpixel exact " + std::to_string(o.x) + " " + std::to_string(o.y) + w);
        }
        g_card_orig.erase(it);
    }
    g_card_order.erase(std::remove(g_card_order.begin(), g_card_order.end(), a), g_card_order.end());
    g_cards_dirty = true;
}

// ---------- криві Hyprland ----------
struct HAnim { double x0 = 0, y0 = 0, x1 = 1, y1 = 1, ms = 0, slide_x = 0, slide_y = 0; bool fade = false; };
static HAnim g_an_special, g_an_move;

static double bezier_at(const HAnim& a, double x) {
    if (x <= 0) return 0;
    if (x >= 1) return 1;
    double lo = 0, hi = 1, t = x;
    for (int i = 0; i < 40; i++) {
        t = (lo + hi) / 2;
        double bx = 3 * (1 - t) * (1 - t) * t * a.x0 + 3 * (1 - t) * t * t * a.x1 + t * t * t;
        (bx < x ? lo : hi) = t;
    }
    return 3 * (1 - t) * (1 - t) * t * a.y0 + 3 * (1 - t) * t * t * a.y1 + t * t * t;
}

// читаємо анімацію з Hyprland (specialWorkspaceIn успадковує specialWorkspace, а той — workspaces → global)
static void cards_read_anims() {
    try {
        json A = json::parse(sysui::hypr_request("j/animations"));
        bool global_on = true;
        try { global_on = json::parse(sysui::hypr_request("j/getoption animations:enabled")).value("int", 1) != 0; } catch (...) {}
        std::map<std::string, json> an; std::map<std::string, json> bz;
        for (auto& x : A[0]) an[x.value("name", "")] = x;
        for (auto& b : A[1]) bz[b.value("name", "")] = b;
        auto pick = [&](std::vector<std::string> chain, HAnim& out) {
            out = HAnim{};
            for (auto& n : chain) {
                if (!an.count(n) || !an[n].value("overridden", false)) continue;
                const json& x = an[n];
                if (!global_on || !x.value("enabled", true)) { out.ms = 0; return; }
                out.ms = x.value("speed", 0.0) * 100.0;   // speed — у сотнях мілісекунд
                std::string b = x.value("bezier", "default");
                if (bz.count(b)) { out.x0 = bz[b].value("X0", 0.0); out.y0 = bz[b].value("Y0", 0.0); out.x1 = bz[b].value("X1", 1.0); out.y1 = bz[b].value("Y1", 1.0); }
                std::string st = x.value("style", "");
                out.fade = st.find("fade") != std::string::npos || st.empty();
                double pct = 1.0;
                size_t sp = st.find(' ');
                if (sp != std::string::npos) { try { pct = std::stod(st.substr(sp + 1)) / 100.0; } catch (...) {} }
                if (st.rfind("slide", 0) == 0) { if (st.find("vert") != std::string::npos) out.slide_y = pct; else out.slide_x = pct; }
                return;
            }
            out.ms = 300; out.x0 = 0.2; out.y0 = 0; out.x1 = 0; out.y1 = 1; out.fade = true;   // нічого не задано — щось розумне
        };
        pick({"specialWorkspaceIn", "specialWorkspace", "workspaces", "global"}, g_an_special);
        pick({"windowsMove", "windows", "global"}, g_an_move);
    } catch (...) {}
}

// ---------- cards_osd (GPU-процес шару) ----------
static GSubprocess* g_cosd = nullptr; static GOutputStream* g_cosd_in = nullptr; static GDataInputStream* g_cosd_out = nullptr;
static bool g_cosd_fresh = false;   // щойно запущений cards_osd ще не знає розкладки
static bool g_anims_known = false;  // криві з hyprctl прочитані (оновлюємо після перезавантаження конфігу)
static std::atomic<gint64> g_special_evt_us{0};   // коли Hyprland повідомив про відкриття / закриття (старт його анімації)
static guint g_cards_pending = 0;
static bool g_arrange_after_close = false, g_cards_closing = false;
static double g_cw = 0, g_ch = 0, g_scroll = 0, g_scroll_max = 0;
static const double CARD_GAP = 36, CARD_SIDE = 60, CARD_TITLE = 38, CARD_BTN = 54, CARD_DOCK = 112;

static void stash_close_space();
static bool stash_is_open();
static void cards_arrange();
static void cards_schedule();
static void cards_scroll_to(double s);
static void stash_restore(const std::string& addr);

static void cosd_dead() {
    if (g_cosd_in) { g_object_unref(g_cosd_in); g_cosd_in = nullptr; }
    if (g_cosd_out) { g_object_unref(g_cosd_out); g_cosd_out = nullptr; }
    if (g_cosd) { g_object_unref(g_cosd); g_cosd = nullptr; }
}
static void cosd_read() {
    if (!g_cosd_out) return;
    g_data_input_stream_read_line_async(g_cosd_out, G_PRIORITY_DEFAULT, nullptr, [](GObject* s, GAsyncResult* r, gpointer) {
        char* line = g_data_input_stream_read_line_finish(G_DATA_INPUT_STREAM(s), r, nullptr, nullptr);
        if (!line) { if ((GObject*)g_cosd_out == s) cosd_dead(); return; }
        std::string l(line); g_free(line);
        if (getenv("MGOS_DEBUG")) g_printerr("cards_osd> %s\n", l.c_str());
        if (l.rfind("restore ", 0) == 0) stash_restore(l.substr(8));
        else if (l == "close") { if (stash_is_open()) stash_close_space(); }
        else if (l.rfind("scroll ", 0) == 0) cards_scroll_to(g_scroll + atoi(l.c_str() + 7) * (g_cw + CARD_GAP));
        cosd_read();
    }, nullptr);
}
static bool cosd_spawn() {
    if (g_cosd) return true;
    std::string bin = sysui::home() + "/.config/SYSui/bin/cards_osd";
    if (access(bin.c_str(), X_OK) != 0) return false;
    g_cosd = g_subprocess_new((GSubprocessFlags)(G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_PIPE), nullptr, bin.c_str(), nullptr);
    if (!g_cosd) return false;
    g_cosd_in = g_subprocess_get_stdin_pipe(g_cosd); g_object_ref(g_cosd_in);
    g_cosd_out = g_data_input_stream_new(g_subprocess_get_stdout_pipe(g_cosd));
    cosd_read();
    g_cosd_fresh = true;
    return true;
}
static void cosd_send(const json& j) {
    if (!cosd_spawn()) return;
    if (g_cosd_fresh && j.value("c", "") != "layout") { g_cosd_fresh = false; g_cards_dirty = true; cards_arrange(); }   // спершу розкладка
    if (j.value("c", "") == "layout") g_cosd_fresh = false;
    std::string l = j.dump() + "\n";
    if (!g_output_stream_write_all(g_cosd_in, l.data(), l.size(), nullptr, nullptr, nullptr)) { g_subprocess_force_exit(g_cosd); cosd_dead(); }
}
static json anim_json(const HAnim& a) {
    return {{"x0", a.x0}, {"y0", a.y0}, {"x1", a.x1}, {"y1", a.y1}, {"ms", a.ms}, {"sx", a.slide_x}, {"sy", a.slide_y}, {"fade", a.fade}};
}

// повернути вікно з простору на поточний робочий стіл (і закрити простір, якщо він відкритий)
static void stash_restore(const std::string& addr) {
    if (addr.empty()) return;
    g_no_drag_until = g_get_monotonic_time() + 1500000;
    cosd_send({{"c", "drop"}, {"a", addr}});   // підписи цієї картки зникають одразу — вікно вже летить на стіл
    veil_lift(addr);
    int ws = 1;
    try { ws = json::parse(sysui::hypr_request("j/activeworkspace")).value("id", 1); } catch (...) {}
    std::string cmd = "[[BATCH]]dispatch movetoworkspacesilent " + std::to_string(ws) + ",address:" + addr;
    // простір зараз зникне: решту карток не пересуваємо, поки він не сховається (подія про переїзд вікна
    // приходить раніше за подію закриття — без цього картки з'їжджались просто під час зникнення)
    if (stash_is_open()) { cmd += ";dispatch togglespecialworkspace mgos-dock"; g_cards_closing = true; }
    cmd += ";dispatch focuswindow address:" + addr;
    sysui::hypr_request(cmd);
    genie::grow_restore(addr);   // вікно росте з іконки в доці
}

static void cards_scroll_to(double s) {
    s = std::clamp(s, 0.0, g_scroll_max);
    if (s == g_scroll) return;
    g_scroll = s;
    cards_arrange();
}

// мінімальний розмір вікна: стискаємо до 1×1, і програма за кілька десятків мс сама повертає свій мінімум
// (Hyprland спершу показує запитаний розмір, справжній — після відповіді програми). Лише поки вікно сховане.
// minw: 0 — ще не міряли, -1 — стиснули й чекаємо відповіді, >0 — відомо.
static void card_measure_start(const std::vector<json>& wins) {
    std::string batch;
    for (auto& c : wins) {
        std::string a = c.value("address", "");
        if (!c.value("floating", false)) batch += "dispatch setfloating address:" + a + ";";
        batch += "dispatch resizewindowpixel exact 1 1,address:" + a + ";";
        g_card_orig[a].minw = g_card_orig[a].minh = -1;
    }
    if (!batch.empty()) sysui::hypr_request("[[BATCH]]" + batch);
    g_timeout_add(160, [](gpointer) -> gboolean { cards_arrange(); return G_SOURCE_REMOVE; }, nullptr);
}

// розкласти картки (вікна + підписи). Нічого не змінилось — нічого й не робимо (анімації не перезапускаються).
static void cards_arrange() {
    if (!sysui::settings().dock_stash_cards) return;
    if (g_cards_closing) { g_arrange_after_close = true; return; }   // простір саме зникає — не рухаємо вікна в нього на очах   // простір саме зникає — не рухаємо вікна в нього на очах
    json cl, mons;
    try { cl = json::parse(sysui::hypr_request("j/clients")); mons = json::parse(sysui::hypr_request("j/monitors")); } catch (...) { return; }
    std::vector<json> win;
    std::set<std::string> present;
    for (auto& c : cl) if (is_stash_client(c)) { card_track(c); win.push_back(c); present.insert(c.value("address", "")); }
    for (auto a : std::vector<std::string>(g_card_order)) if (!present.count(a)) card_untrack(a, false);   // закрили — забуваємо
    for (auto it = g_card_orig.begin(); it != g_card_orig.end(); ) it = present.count(it->first) ? std::next(it) : g_card_orig.erase(it);
    auto idx = [](const std::string& a) { auto i = std::find(g_card_order.begin(), g_card_order.end(), a); return (long)(i - g_card_order.begin()); };
    std::sort(win.begin(), win.end(), [&](const json& a, const json& b) { return idx(a.value("address", "")) < idx(b.value("address", "")); });

    // мінімуми нових вікон (поки простір закритий, цього не видно): спершу стискаємо, розкладаємо — коли програми відповіли
    std::vector<json> fresh_w;
    for (auto& c : win) {
        auto& o = g_card_orig[c.value("address", "")];
        if (o.minw == 0) fresh_w.push_back(c);
        else if (o.minw < 0) { o.minw = std::max(1, c["size"][0].get<int>()); o.minh = std::max(1, c["size"][1].get<int>()); }
    }
    if (!fresh_w.empty()) { card_measure_start(fresh_w); return; }

    // монітор, на якому відкривається простір (сфокусований)
    double g_mx = 0, g_my = 0, g_W = 1920, g_H = 1080, g_top_strip = 0;
    for (auto& m : mons) if (m.value("focused", false) || &m == &mons[0]) {
        double sc = m.value("scale", 1.0), pw = m.value("width", 1920), ph = m.value("height", 1080);
        if (m.value("transform", 0) % 2) std::swap(pw, ph);
        g_mx = m.value("x", 0); g_my = m.value("y", 0); g_W = std::round(pw / sc); g_H = std::round(ph / sc);
        g_top_strip = (m.contains("reserved") && m["reserved"].is_array() && m["reserved"].size() >= 2) ? m["reserved"][1].get<double>() : 0;
        if (m.value("focused", false)) break;
    }

    // розмір картки: усі в ряд, якщо влазять; не менше ~28% екрана (інакше — гортання); не менше мінімуму жодного вікна
    int n = (int)win.size();
    double top = g_top_strip + CARD_TITLE + 14, bottom = g_H - CARD_DOCK - CARD_BTN;
    double cw = n ? std::min(g_W * 0.46, (g_W - 2 * CARD_SIDE - (n - 1) * CARD_GAP) / n) : 0;
    cw = std::max(cw, g_W * 0.28);
    double ch = cw * g_H / g_W;
    if (ch > bottom - top) { ch = bottom - top; cw = ch * g_W / g_H; }
    double S = 1;
    for (auto& c : win) { auto& o = g_card_orig[c.value("address", "")]; S = std::max({S, o.minw / cw, o.minh / ch}); }
    cw = std::ceil(cw * S); ch = std::ceil(ch * S);
    double row = n * cw + std::max(0, n - 1) * CARD_GAP, inner = g_W - 2 * CARD_SIDE;
    double old_max = g_scroll_max;
    g_scroll_max = std::max(0.0, row - inner);
    if (g_scroll_max > old_max) g_scroll = g_scroll_max;   // додалось вікно — показуємо найновіше (праворуч)
    g_scroll = std::clamp(g_scroll, 0.0, g_scroll_max);
    double x0 = g_scroll_max > 0 ? CARD_SIDE - g_scroll : (g_W - row) / 2;
    double y0 = ch < bottom - top ? top + (bottom - top - ch) / 2 : top;
    g_cw = cw; g_ch = ch;

    // вікна: лише те, що відрізняється (інакше Hyprland перезапускає анімацію руху)
    std::string batch;
    for (int i = 0; i < n; i++) {
        const json& c = win[i];
        std::string a = c.value("address", ""), w = ",address:" + a;
        int x = (int)std::lround(g_mx + x0 + i * (cw + CARD_GAP)), y = (int)std::lround(g_my + y0);
        if (!c.value("floating", false)) batch += "dispatch setfloating address:" + a + ";";
        if (c["size"][0] != (int)cw || c["size"][1] != (int)ch)
            batch += "dispatch resizewindowpixel exact " + std::to_string((int)cw) + " " + std::to_string((int)ch) + w + ";";
        if (!c.contains("at") || c["at"][0] != x || c["at"][1] != y)
            batch += "dispatch movewindowpixel exact " + std::to_string(x) + " " + std::to_string(y) + w + ";";
    }
    if (!batch.empty()) sysui::hypr_request("[[BATCH]]" + batch);
    g_cards_dirty = false;
    cards_save();

    // шар підписів (cards_osd): їдуть з тієї ж точки й тією ж кривою, що й вікна
    double radius = 0;
    try { radius = json::parse(sysui::hypr_request("j/getoption decoration:rounding")).value("int", 0); } catch (...) {}
    if (!g_anims_known) { cards_read_anims(); g_anims_known = true; }
    json cards_j = json::array();
    for (int i = 0; i < n; i++) {
        std::string a = win[i].value("address", ""), cls = to_lower(win[i].value("class", ""));
        std::string title = win[i].value("title", ""); if (title.empty()) title = cls;
        std::string icon = find_icon_for_class(cls);
        if (icon.empty() || (icon[0] != '/' && !icon_displayable(icon))) icon = "application-x-executable";
        cards_j.push_back({{"a", a}, {"title", title}, {"icon", icon}, {"x", x0 + i * (cw + CARD_GAP)}, {"y", y0}});
    }
    // клікабельне все, крім топбару і смуги доку (окремі шари — їх не перекриваємо)
    json input = {0, (int)g_top_strip, (int)g_W, std::max(0, (int)(g_H - g_top_strip - CARD_DOCK + 30))};
    cosd_send({{"c", "layout"}, {"W", g_W}, {"H", g_H}, {"input", input}, {"cw", cw}, {"ch", ch}, {"radius", (int)radius},
               {"move", anim_json(g_an_move)}, {"cards", cards_j}});
}

// зміни в просторі приходять пачками (перенос + фокус + розмір) — розкладаємо раз, трохи згодом
static void cards_schedule() {
    if (g_cards_pending) return;
    g_cards_pending = g_timeout_add(30, [](gpointer) -> gboolean { g_cards_pending = 0; cards_arrange(); return G_SOURCE_REMOVE; }, nullptr);
}

// Hyprland відкрив / закрив простір — шар повторює його анімацію (відлік від моменту події, а не від цього виклику)
static void cards_on_special(bool open) {
    if (!sysui::settings().dock_stash_cards) return;
    gint64 t0 = g_special_evt_us.load();
    if (!t0) t0 = g_get_monotonic_time();
    // на відкритті — жодних зайвих запитів до Hyprland: криві вже прочитані, картки розкладені, поки простір був закритий
    if (!g_anims_known) { cards_read_anims(); g_anims_known = true; }
    if (open) veil_lift_all();   // вікна-картки мають бути видимі одразу
    if (open) {
        if (g_cards_pending) { g_source_remove(g_cards_pending); g_cards_pending = 0; }
        g_cards_closing = false; g_arrange_after_close = false;
        if (g_cards_dirty || !g_cosd) cards_arrange();
        cosd_send({{"c", "show"}, {"t0", t0}, {"an", anim_json(g_an_special)}});
    } else {
        cosd_send({{"c", "hide"}, {"t0", t0}, {"an", anim_json(g_an_special)}});
        // поки простір зникає, вікна в ньому не рухаємо; після — доробляємо відкладене
        g_cards_closing = true;
        g_timeout_add((guint)std::max(50.0, g_an_special.ms + 30), [](gpointer) -> gboolean {
            g_cards_closing = false;
            if (g_arrange_after_close) { g_arrange_after_close = false; cards_schedule(); }
            return G_SOURCE_REMOVE;
        }, nullptr);
    }
}

// ---- вікно, що йде в простір, тримаємо невидимим, доки не стихнуть усі анімації ----
// Після «джина» / Super+Q вікно переноситься в простір, а картки одразу роблять його плаваючим і міняють розмір.
// Якщо в цей момент вікно вже непрозоре, Hyprland анімує це на екрані — після анімації згортання «моргала» примара
// вікна. Тому непрозорість, розмиття й анімації повертаємо, лише коли все стихло (простір закритий — цього не видно),
// або одразу, якщо простір відкрили / вікно повернули.
static std::map<std::string, guint> g_veil;
static void veil_lift(const std::string& a) {
    auto it = g_veil.find(a);
    if (it == g_veil.end()) return;
    if (it->second) g_source_remove(it->second);
    g_veil.erase(it);
    std::string sp = "dispatch setprop address:" + a;
    sysui::hypr_request("[[BATCH]]" + sp + " opacity 1.0;" + sp + " no_blur 0;" + sp + " no_shadow 0;" + sp + " no_anim 0");
}
static void veil_lift_all() { for (auto a : [] { std::vector<std::string> v; for (auto& [k, _] : g_veil) v.push_back(k); return v; }()) veil_lift(a); }
// вікно вже невидиме (opacity 0, no_anim) — лише запланувати, коли повернути
static void veil_keep(const std::string& a, guint ms = 900) {
    auto it = g_veil.find(a);
    if (it != g_veil.end() && it->second) g_source_remove(it->second);
    g_veil[a] = g_timeout_add_full(G_PRIORITY_DEFAULT, ms, [](gpointer d) -> gboolean {
        std::string a((char*)d);
        auto it = g_veil.find(a);
        if (it != g_veil.end()) { it->second = 0; veil_lift(a); }
        return G_SOURCE_REMOVE;
    }, g_strdup(a.c_str()), g_free);
}

// movewindowv2: вікно ADDR переїхало на стіл WSNAME
static void cards_on_move(const std::string& addr, const std::string& wsname) {
    if (!sysui::settings().dock_stash_cards) return;
    if (wsname == DOCK_STASH) {
        try { for (auto& c : json::parse(sysui::hypr_request("j/clients"))) if (c.value("address", "") == addr) card_track(c); } catch (...) {}
        cards_save();
        cards_schedule();
    } else if (g_card_orig.count(addr) || std::count(g_card_order.begin(), g_card_order.end(), addr)) {
        card_untrack(addr, true);
        cards_save();
        cards_schedule();
    }
}

static void cards_on_close(const std::string& addr) {
    if (!std::count(g_card_order.begin(), g_card_order.end(), addr)) return;
    card_untrack(addr, false);
    cards_save();
    cards_schedule();
}

// три пальці вгору, поки відкритий простір: повернути картку під курсором (або сфокусовану, або останню)
static bool cards_gesture_restore() {
    if (!g_stash_open || !sysui::settings().dock_stash_cards) return false;
    try {
        json cl = json::parse(sysui::hypr_request("j/clients"));
        json cp = json::parse(sysui::hypr_request("j/cursorpos"));
        json aw = json::parse(sysui::hypr_request("j/activewindow"));
        int px = cp.value("x", -1), py = cp.value("y", -1);
        std::string pick, last;
        for (auto& c : cl) {
            if (!is_stash_client(c)) continue;
            std::string a = c.value("address", "");
            int x = c["at"][0], y = c["at"][1], w = c["size"][0], h = c["size"][1];
            if (px >= x && px < x + w && py >= y && py < y + h) pick = a;
            last = a;
        }
        if (pick.empty() && is_stash_client(aw)) pick = aw.value("address", "");
        if (pick.empty() && !g_card_order.empty()) pick = g_card_order.back();
        if (pick.empty()) pick = last;
        if (pick.empty()) return false;
        stash_restore(pick);
        return true;
    } catch (...) {}
    return false;
}

#include <sys/stat.h>
#include <cerrno>
#include <csignal>
#include <sstream>
// ===================== Панель дій програми (ПКМ / довге утримання по іконці) =====================
// НЕ окреме вікно: GtkRevealer g_ap_rev живе всередині тієї ж плашки доку (.dock-wrapper) НАД рядом іконок.
// Розкриття → плашка доку росте вгору одним блоком (layer доку прив'язаний до низу), іконки на місці.
// Клік повз / Esc: на час відкриття Hyprland-бінди bindn (НЕ споживають подію) на ЛКМ/ПКМ/Esc шлють
// доку SIGWINCH (клік → закрити, якщо курсор поза плашкою) / SIGHUP (Esc → закрити). Бінди знімаються
// при закритті та при старті доку. Таймери живуть лише поки панель відкрита.
static GtkWidget *g_ap_rev = nullptr, *g_ap_btn = nullptr, *g_ap_panel = nullptr, *g_ap_plate = nullptr;
// видима плашка доку → $XDG_RUNTIME_DIR/mgos-dock-plate («x y w h r», логічні px від кута layer-а) для плагіна mgos-glass
static gboolean dock_plate_export(gpointer) {
    static std::string last;
    const char* rt = getenv("XDG_RUNTIME_DIR");
    if (!rt || !g_ap_plate || !g_window) return G_SOURCE_CONTINUE;
    graphene_rect_t r; std::string out;
    if (gtk_widget_get_mapped(g_ap_plate) && gtk_widget_compute_bounds(g_ap_plate, g_window, &r) && r.size.width > 3) {
        char ln[96]; snprintf(ln, sizeof ln, "%d %d %d %d 22\n", (int)r.origin.x, (int)r.origin.y, (int)r.size.width, (int)r.size.height);
        out = ln;
    }
    if (out == last) return G_SOURCE_CONTINUE;
    last = out;
    std::string pp = std::string(rt) + "/mgos-dock-plate", tmp = pp + ".tmp";
    if (out.empty()) { unlink(pp.c_str()); return G_SOURCE_CONTINUE; }
    if (FILE* f = fopen(tmp.c_str(), "w")) { fputs(out.c_str(), f); fclose(f); rename(tmp.c_str(), pp.c_str()); }
    return G_SOURCE_CONTINUE;
}
static gint64 g_ap_open_us = 0;
static bool g_ap_binds_on = false;
static GtkCssProvider* g_ap_css = nullptr;
static guint g_ap_vol_t = 0, g_ap_tick = 0, g_ap_close_t = 0; static int g_ap_vol_val = 0;

static void ap_sh(const std::string& c) { std::string s = c + " >/dev/null 2>&1 &"; if (system(s.c_str())) {} }
static std::string ap_trim(std::string s) { while (!s.empty() && (s.back() == '\n' || s.back() == ' ')) s.pop_back(); return s; }

static void ap_binds(bool on) {
    if (on == g_ap_binds_on) return;
    g_ap_binds_on = on;
    if (on) sysui::hypr_request("[[BATCH]]keyword bindn , mouse:272, exec, pkill -WINCH -x dock;"
                                "keyword bindn , mouse:273, exec, pkill -WINCH -x dock;"
                                "keyword bindn , Escape, exec, pkill -HUP -x dock");
    else sysui::hypr_request("[[BATCH]]keyword unbind , mouse:272;keyword unbind , mouse:273;keyword unbind , Escape");
}

static void ap_close() {
    if (!g_ap_is_open) return;
    g_ap_is_open = false; g_ap_btn = nullptr;
    if (g_ap_tick) { g_source_remove(g_ap_tick); g_ap_tick = 0; }
    ap_binds(false);
    dock_input_region(true);
    if (g_ap_panel) gtk_widget_remove_css_class(g_ap_panel, "shown");   // спершу гасне вміст (80 мс)…
    if (g_ap_close_t) g_source_remove(g_ap_close_t);
    g_ap_close_t = g_timeout_add(80, +[](gpointer) -> gboolean {   // …потім плашка опускається (200 мс)
        g_ap_close_t = 0;
        if (!g_ap_is_open && g_ap_rev) {
            gtk_revealer_set_transition_duration(GTK_REVEALER(g_ap_rev), 200);
            gtk_revealer_set_reveal_child(GTK_REVEALER(g_ap_rev), FALSE);
        }
        return G_SOURCE_REMOVE; }, nullptr);
}

// Вікно доку має СТАЛУ висоту (DOCK_WIN_MIN_H, прозорий запас зверху), плашка притиснута до низу.
// Інакше при рості/згортанні панелі дій шар змінював розмір, і Hyprland кадр-два показував
// менший буфер на старій позиції → «підскок» доку вгору при закритті.
static constexpr int DOCK_WIN_MIN_H = 460;
static int g_ir_last = -2;
static int dock_plate_h() {
    if (!g_outer) return 0;
    return std::max(0, gtk_widget_get_height(g_outer));
}
// кліки в прозорому запасі над доком мають іти у вікна під ним → input region лише по плашці
// (+ запас під збільшені іконки). Під час анімації панелі — усе вікно (плашка міняє висоту щокадру).
static void dock_input_region(bool force) {
    if (!g_window || !g_outer || !gtk_widget_get_mapped(g_window)) return;
    GdkSurface* s = gtk_native_get_surface(GTK_NATIVE(g_window));
    if (!s) return;
    int y0 = 0;
    bool animating = g_ap_busy && !(g_ap_is_open && g_ap_rev && gtk_revealer_get_child_revealed(GTK_REVEALER(g_ap_rev)));
    if (!animating) {
        graphene_rect_t r;
        if (!gtk_widget_compute_bounds(g_outer, g_window, &r)) return;
        y0 = std::max(0, (int)r.origin.y - (g_ap_is_open ? 0 : mag_headroom()));
    }
    if (!force && y0 == g_ir_last) return;
    g_ir_last = y0;
    cairo_rectangle_int_t rc = { 0, y0, 10000, 10000 };
    cairo_region_t* reg = cairo_region_create_rectangle(&rc);
    gdk_surface_set_input_region(s, reg);
    cairo_region_destroy(reg);
}

// кнопка: гліф + (необов'язково) підпис; підписи еліпсуються, щоб панель не розширювала плашку
static GtkWidget* ap_button(const std::string& glyph, const std::string& label, const char* cls, std::function<void(GtkWidget*)> fn) {
    GtkWidget* b = gtk_button_new();
    gtk_widget_add_css_class(b, "ap-btn");
    if (cls && *cls) gtk_widget_add_css_class(b, cls);
    GtkWidget* bx = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_halign(bx, GTK_ALIGN_FILL);
    if (!glyph.empty()) { GtkWidget* g = gtk_label_new(glyph.c_str()); gtk_widget_add_css_class(g, "ap-glyph"); gtk_box_append(GTK_BOX(bx), g); }
    if (!label.empty()) {
        GtkWidget* l = gtk_label_new(label.c_str());
        gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END); gtk_label_set_max_width_chars(GTK_LABEL(l), 3);
        gtk_widget_set_hexpand(l, TRUE); gtk_label_set_xalign(GTK_LABEL(l), glyph.empty() ? 0.5f : 0.0f);
        g_object_set_data(G_OBJECT(b), "lbl", l);
        gtk_box_append(GTK_BOX(bx), l);
    }
    gtk_button_set_child(GTK_BUTTON(b), bx);
    gtk_widget_set_hexpand(b, TRUE);
    auto* f = new std::function<void(GtkWidget*)>(fn);
    g_signal_connect_data(b, "clicked", G_CALLBACK(+[](GtkButton* bb, gpointer p) { (*(std::function<void(GtkWidget*)>*)p)(GTK_WIDGET(bb)); }),
                          f, +[](gpointer p, GClosure*) { delete (std::function<void(GtkWidget*)>*)p; }, (GConnectFlags)0);
    return b;
}
static void ap_btn_label(GtkWidget* b, const char* t) {
    if (GtkWidget* l = (GtkWidget*)g_object_get_data(G_OBJECT(b), "lbl")) gtk_label_set_text(GTK_LABEL(l), t);
}
// дрібна кнопка ряду керування: гліф над 1-слівним підписом
static GtkWidget* ap_mini(const char* glyph, const char* label, const char* tip, const char* cls, std::function<void(GtkWidget*)> fn) {
    GtkWidget* b = ap_button("", "", cls, fn);
    gtk_widget_add_css_class(b, "ap-mini");
    GtkWidget* bx = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget* g = gtk_label_new(glyph); gtk_widget_add_css_class(g, "ap-glyph");
    GtkWidget* l = gtk_label_new(label); gtk_widget_add_css_class(l, "ap-mini-lbl");
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END); gtk_label_set_max_width_chars(GTK_LABEL(l), 3);
    gtk_box_append(GTK_BOX(bx), g); gtk_box_append(GTK_BOX(bx), l);
    g_object_set_data(G_OBJECT(b), "lbl", l);
    gtk_button_set_child(GTK_BUTTON(b), bx);
    gtk_widget_set_tooltip_text(b, tip);
    return b;
}

// повзунок 0..100 (+ відсоток праворуч); команда = prefix + значення (ціле або частка 0..1) + tail; не частіше 30 мс
struct ApVol { std::string pre, tail; bool frac; };
static ApVol g_ap_vol;
static GtkWidget* ap_slider(double init, const std::string& cmd_prefix, bool fraction, const char* suffix, const char* icon) {
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget* il = gtk_label_new(icon); gtk_widget_add_css_class(il, "ap-lbl");
    GtkWidget* sc = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 5);
    gtk_scale_set_draw_value(GTK_SCALE(sc), FALSE);
    gtk_range_set_increments(GTK_RANGE(sc), 5, 5);
    gtk_widget_add_css_class(sc, "ap-scale");
    gtk_widget_set_hexpand(sc, TRUE);
    gtk_widget_set_size_request(sc, 60, -1);
    gtk_range_set_value(GTK_RANGE(sc), init);
    char pc[16]; snprintf(pc, sizeof pc, "%d%%", (int)(init + 0.5));
    GtkWidget* pl = gtk_label_new(pc); gtk_widget_add_css_class(pl, "ap-lbl"); gtk_label_set_width_chars(GTK_LABEL(pl), 4);
    g_object_set_data(G_OBJECT(sc), "pct", pl);
    auto* info = new ApVol{cmd_prefix, suffix, fraction};
    g_signal_connect_data(sc, "value-changed", G_CALLBACK(+[](GtkRange* r, gpointer p) {
        g_ap_vol_val = (int)(gtk_range_get_value(r) + 0.5); g_ap_vol = *(ApVol*)p;
        char t[16]; snprintf(t, sizeof t, "%d%%", g_ap_vol_val);
        if (GtkWidget* l = (GtkWidget*)g_object_get_data(G_OBJECT(r), "pct")) gtk_label_set_text(GTK_LABEL(l), t);
        if (g_ap_vol_t) return;
        g_ap_vol_t = g_timeout_add(30, +[](gpointer) -> gboolean {
            g_ap_vol_t = 0; char v[32];
            if (g_ap_vol.frac) g_ascii_formatd(v, sizeof v, "%.2f", g_ap_vol_val / 100.0); else snprintf(v, sizeof v, "%d", g_ap_vol_val);
            ap_sh(g_ap_vol.pre + v + g_ap_vol.tail);
            return G_SOURCE_REMOVE;
        }, nullptr);
    }), info, +[](gpointer p, GClosure*) { delete (ApVol*)p; }, (GConnectFlags)0);
    gtk_box_append(GTK_BOX(row), il); gtk_box_append(GTK_BOX(row), sc); gtk_box_append(GTK_BOX(row), pl);
    return row;
}

static void ap_load_css() {
    bool light = sysui::is_light_theme();
    std::string acc = sysui::accent_ui();
    std::string fg = light ? "#1d1d1f" : "#f2f2f2";
    std::string fg2 = light ? "rgba(0,0,0,0.55)" : "rgba(255,255,255,0.60)";
    std::string btn = light ? "rgba(0,0,0,0.07)" : "rgba(255,255,255,0.10)";
    std::string btnh = light ? "rgba(0,0,0,0.13)" : "rgba(255,255,255,0.18)";
    std::string btna = light ? "rgba(0,0,0,0.20)" : "rgba(0,0,0,0.25)";
    std::string sep = light ? "rgba(0,0,0,0.10)" : "rgba(255,255,255,0.10)";
    std::string css =
        // вміст панелі — без власного фону/рамки/тіні: його фон = сама плашка доку
        ".ap-panel { padding: 8px 4px 6px 4px; opacity: 0; transform: translateY(8px);"
        "  transition: opacity 80ms ease-in, transform 80ms ease-in; }\n"
        ".ap-panel.shown { opacity: 1; transform: none;"
        "  transition: opacity 190ms cubic-bezier(0.22,1,0.36,1) 70ms, transform 190ms cubic-bezier(0.22,1,0.36,1) 70ms; }\n"
        ".ap-name { color: " + fg + "; font-weight: 700; font-size: 18px; }\n"
        ".ap-status { color: " + fg2 + "; font-size: 14px; }\n"
        ".ap-btn { min-height: 34px; border-radius: 10px; padding: 0 8px; border: none; box-shadow: none; background: " + btn + "; color: " + fg + "; font-size: 14px; }\n"
        ".ap-btn:hover { background: " + btnh + "; }\n"
        ".ap-btn:active { background: " + btna + "; }\n"
        ".ap-btn.big { min-height: 40px; font-weight: 600; }\n"
        ".ap-btn.red { background: #e5484d; color: #fff; } .ap-btn.red:hover { background: #f0616a; }\n"
        ".ap-btn.green { background: #30a46c; color: #fff; } .ap-btn.green:hover { background: #3cb179; }\n"
        ".ap-btn.accent { background: " + acc + "; color: #fff; }\n"
        ".ap-btn.danger { background: rgba(229,72,77,0.16); color: " + std::string(light ? "#c62f35" : "#ff8a8e") + "; }\n"
        ".ap-btn.danger:hover { background: rgba(229,72,77,0.30); }\n"
        ".ap-btn.danger.armed { background: #e5484d; color: #fff; }\n"
        ".ap-mini { min-height: 46px; padding: 2px 4px; }\n"
        ".ap-mini-lbl { font-size: 13px; }\n"
        ".ap-win { min-height: 36px; font-size: 14px; } .ap-x { min-width: 36px; min-height: 36px; padding: 0; font-size: 14px; }\n"
        ".ap-glyph { font-size: 18px; }\n"
        ".ap-sep { min-height: 1px; background: " + sep + "; margin: 2px 6px; }\n"
        ".ap-lbl { color: " + fg2 + "; font-size: 13px; }\n"
        ".ap-scale trough { min-height: 6px; border-radius: 3px; background: " + btn + "; }\n"
        ".ap-scale highlight { background: " + acc + "; border-radius: 3px; }\n"
        ".ap-scale slider { min-width: 14px; min-height: 14px; border-radius: 7px; background: #fff; box-shadow: 0 1px 3px rgba(0,0,0,0.4); }\n";
    if (!g_ap_css) {
        g_ap_css = gtk_css_provider_new();
        gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(g_ap_css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);
    }
    gtk_css_provider_load_from_string(g_ap_css, css.c_str());
}

static double ap_get_vol(const char* target) {
    std::string o = exec(std::string("wpctl get-volume ") + target + " 2>/dev/null");
    size_t p = o.find("Volume:");
    return p == std::string::npos ? 0.0 : g_ascii_strtod(o.c_str() + p + 7, nullptr) * 100.0;   // не atof: локаль uk_UA має кому
}
static bool ap_muted(const char* target) {
    return exec(std::string("wpctl get-volume ") + target + " 2>/dev/null").find("MUTED") != std::string::npos;
}
static std::string ap_dev_name(const char* target) {
    std::string o = exec(std::string("wpctl inspect ") + target + " 2>/dev/null | grep -m1 'node.description' | cut -d'\"' -f2");
    return ap_trim(o);
}
static void ap_mic_style(GtkWidget* b) {
    bool m = ap_muted("@DEFAULT_AUDIO_SOURCE@");
    if (m) gtk_widget_add_css_class(b, "red"); else gtk_widget_remove_css_class(b, "red");
    ap_btn_label(b, m ? "Мікро вимкнено" : "Мікро увімкнено");
    if (GtkWidget* bx = gtk_button_get_child(GTK_BUTTON(b)))
        if (GtkWidget* g = gtk_widget_get_first_child(bx)) gtk_label_set_text(GTK_LABEL(g), m ? "\U000F036D" : "\U000F036C");   // nf-md-microphone_off / microphone
}

// SIGWINCH від bindn (ЛКМ/ПКМ будь-де): закрити, якщо курсор ПОЗА плашкою доку.
// Клік у самому доку обробляє док (ПКМ по іншій іконці перемикає, повторний ПКМ закриває).
static gboolean ap_on_click_sig(gpointer) {
    if (!g_ap_is_open || !g_window || !g_ap_plate) return G_SOURCE_CONTINUE;
    if (g_get_monotonic_time() - g_ap_open_us < 150000) return G_SOURCE_CONTINUE;   // той самий ПКМ, що відкрив
    double cx = -1, cy = -1;
    try { json j = json::parse(sysui::hypr_request("j/cursorpos")); cx = j.value("x", -1.0); cy = j.value("y", -1.0); }
    catch (...) { return G_SOURCE_CONTINUE; }
    int mw = 1920, mh = 1080; get_monitor_size(mw, mh);
    int ww = gtk_widget_get_width(g_window), wh = gtk_widget_get_height(g_window);
    graphene_rect_t r;
    if (!gtk_widget_compute_bounds(g_ap_plate, g_window, &r)) return G_SOURCE_CONTINUE;
    double x0 = (mw - ww) / 2.0 + r.origin.x, y0 = mh - wh + r.origin.y;
    bool inside = cx >= x0 - 2 && cx <= x0 + r.size.width + 2 && cy >= y0 - 2 && cy <= y0 + r.size.height + 2;
    if (!inside) ap_close();
    return G_SOURCE_CONTINUE;
}

static int ap_proc_uid(int pid) {
    struct stat st; std::string p = "/proc/" + std::to_string(pid);
    return stat(p.c_str(), &st) == 0 ? (int)st.st_uid : -1;
}
static std::string ap_proc_info(int pid) {
    if (pid <= 0) return "";
    long rss = 0; { std::ifstream f("/proc/" + std::to_string(pid) + "/status"); std::string l;
        while (std::getline(f, l)) if (l.rfind("VmRSS:", 0) == 0) { rss = atol(l.c_str() + 6); break; } }
    double cpu = -1;
    { std::ifstream f("/proc/" + std::to_string(pid) + "/stat"); std::string s; std::getline(f, s);
      size_t rp = s.rfind(')');
      if (rp != std::string::npos) {
          std::istringstream is(s.substr(rp + 2)); std::vector<std::string> v; std::string t; while (is >> t) v.push_back(t);
          if (v.size() > 19) {
              double ticks = sysconf(_SC_CLK_TCK), ut = atof(v[11].c_str()) + atof(v[12].c_str()), st0 = atof(v[19].c_str());
              std::ifstream u("/proc/uptime"); double up = 0; u >> up;
              double el = up - st0 / ticks; if (el > 0.5) cpu = 100.0 * (ut / ticks) / el;
          }
      } }
    char b[128];
    if (cpu >= 0) snprintf(b, sizeof b, "PID %d · %.0f МБ · CPU %.1f%%", pid, rss / 1024.0, cpu);
    else snprintf(b, sizeof b, "PID %d · %.0f МБ", pid, rss / 1024.0);
    return b;
}
static void ap_force_kill(int pid, const std::string& addr) {
    if (pid <= 1) return;
    if (ap_proc_uid(pid) == 0 || (kill(pid, SIGKILL) != 0 && errno == EPERM)) {
        ap_sh("pkexec kill -9 " + std::to_string(pid));   // root-процес: polkit-діалог, не sudo в терміналі
        return;
    }
    ap_sh("pkill -9 -P " + std::to_string(pid));
    (void)addr;
}

static GtkWidget* ap_build(GtkWidget* btn, const std::string& force_cls) {
    const char* addr_c = (const char*)g_object_get_data(G_OBJECT(btn), "window-address");
    const char* cls_c = (const char*)g_object_get_data(G_OBJECT(btn), "app-id");
    std::string addr = addr_c ? addr_c : "", cls = cls_c ? cls_c : "";
    std::string lcls = to_lower(force_cls.empty() ? cls : force_cls);
    const char* tip = gtk_widget_get_tooltip_text(btn);
    std::string name = tip ? tip : cls;
    if (size_t nl = name.find('\n'); nl != std::string::npos) name.resize(nl);
    std::string title; int pid = -1, nwin = 0; bool fs = false;
    try {
        for (auto& c : get_clients()) {
            if (to_lower(c.value("class", "")) == to_lower(cls)) nwin++;
            if (c.value("address", "") == addr) { title = c.value("title", ""); pid = c.value("pid", -1); fs = c.value("fullscreen", 0) != 0; }
        }
    } catch (...) {}

    auto has = [&](std::initializer_list<const char*> l) { for (auto s : l) if (lcls.find(s) != std::string::npos) return true; return false; };
    bool discord = has({"discord", "vesktop", "armcord", "legcord", "webcord"});
    bool player = has({"spotify", "mpv", "vlc", "rhythmbox", "audacious", "strawberry", "lollypop", "clementine", "elisa", "amberol"});
    std::string pl = lcls.find("spotify") != std::string::npos ? "playerctl -p spotify " : "playerctl ";

    GtkWidget* panel = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_add_css_class(panel, "ap-panel");
    gtk_widget_set_hexpand(panel, TRUE);
    // НЕ вішати на панель gesture з CLAIM на "pressed": це deny-ить жести дочірніх GtkButton
    // (кнопка claim-ить лише на release) → "clicked" не приходив, кнопки панелі не натискались (#199 р.6).

    // шапка: ім'я + стан
    GtkWidget* hd = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    GtkWidget* ln = gtk_label_new(name.c_str());
    gtk_widget_add_css_class(ln, "ap-name"); gtk_label_set_xalign(GTK_LABEL(ln), 0);
    gtk_label_set_ellipsize(GTK_LABEL(ln), PANGO_ELLIPSIZE_END); gtk_label_set_max_width_chars(GTK_LABEL(ln), 3);
    gtk_box_append(GTK_BOX(hd), ln);
    std::string status;
    if (discord) status = "● онлайн" + (title.empty() ? std::string() : " · " + title);
    else if (player) { std::string m = ap_trim(exec(pl + "metadata --format '{{artist}} — {{title}}' 2>/dev/null")); status = (m.empty() || m == "—" || m == " —") ? "нічого не грає" : m; }
    else status = nwin == 0 ? "не запущено" : nwin == 1 ? "1 вікно" : std::to_string(nwin) + (nwin < 5 ? " вікна" : " вікон");
    GtkWidget* ls = gtk_label_new(status.c_str());
    gtk_widget_add_css_class(ls, "ap-status"); gtk_label_set_xalign(GTK_LABEL(ls), 0);
    gtk_label_set_ellipsize(GTK_LABEL(ls), PANGO_ELLIPSIZE_END); gtk_label_set_max_width_chars(GTK_LABEL(ls), 3);
    gtk_box_append(GTK_BOX(hd), ls);
    gtk_box_append(GTK_BOX(panel), hd);

    auto row = [](int sp) { GtkWidget* r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, sp); gtk_box_set_homogeneous(GTK_BOX(r), TRUE); return r; };

    if (discord) {   // A. Discord
        GtkWidget* r = row(8);
        GtkWidget* mic = ap_button("\U000F036C", "Мікро", "big", [](GtkWidget* b) {
            ap_sh("wpctl set-mute @DEFAULT_AUDIO_SOURCE@ toggle");
            g_timeout_add(120, +[](gpointer p) -> gboolean { if (GTK_IS_BUTTON(p)) ap_mic_style(GTK_WIDGET(p)); return G_SOURCE_REMOVE; }, b);
        });
        ap_mic_style(mic);
        gtk_box_append(GTK_BOX(r), mic);
        gtk_box_append(GTK_BOX(r), ap_button("\U000F03F2", "У дзвінок", "big green", [addr](GtkWidget*) {   // nf-md-phone
            if (!addr.empty()) ap_sh("hyprctl dispatch focuswindow address:" + addr); ap_close(); }));
        gtk_box_append(GTK_BOX(panel), r);
        gtk_box_append(GTK_BOX(panel), ap_slider(ap_get_vol("@DEFAULT_AUDIO_SINK@"), "wpctl set-volume @DEFAULT_AUDIO_SINK@ ", false, "%", "\U000F057E"));
        std::string dv = ap_dev_name("@DEFAULT_AUDIO_SINK@"), di = ap_dev_name("@DEFAULT_AUDIO_SOURCE@");
        GtkWidget* dl = gtk_label_new(("🔈 " + dv + "   🎤 " + di).c_str());
        gtk_widget_add_css_class(dl, "ap-lbl"); gtk_label_set_xalign(GTK_LABEL(dl), 0); gtk_label_set_ellipsize(GTK_LABEL(dl), PANGO_ELLIPSIZE_END); gtk_label_set_max_width_chars(GTK_LABEL(dl), 3);
        gtk_box_append(GTK_BOX(panel), dl);
    } else if (player) {   // B. Плеєр
        GtkWidget* r = row(8);
        gtk_box_append(GTK_BOX(r), ap_button("\U000F04AE", "", "", [pl](GtkWidget*) { ap_sh(pl + "previous"); }));   // skip_previous
        bool playing = ap_trim(exec(pl + "status 2>/dev/null")) == "Playing";
        GtkWidget* pp = ap_button(playing ? "\U000F03E4" : "\U000F040A", "", "accent", [pl](GtkWidget*) { ap_sh(pl + "play-pause"); });   // pause / play
        gtk_box_append(GTK_BOX(r), pp);
        gtk_box_append(GTK_BOX(r), ap_button("\U000F04AD", "", "", [pl](GtkWidget*) { ap_sh(pl + "next"); }));   // skip_next
        gtk_box_append(GTK_BOX(panel), r);
        std::string pv = exec(pl + "volume 2>/dev/null");
        gtk_box_append(GTK_BOX(panel), ap_slider(g_ascii_strtod(pv.c_str(), nullptr) * 100.0, pl + "volume ", true, "", "\U000F057E"));
        // стан/трек — раз на 1 с, лише поки панель відкрита (таймер знищує ap_close)
        struct PT { std::string pl; GtkWidget *ls, *pp; };
        if (g_ap_tick) g_source_remove(g_ap_tick);
        g_ap_tick = g_timeout_add_seconds_full(G_PRIORITY_DEFAULT, 1, +[](gpointer d) -> gboolean {
            auto* t = (PT*)d;
            if (!g_ap_is_open) return G_SOURCE_CONTINUE;
            std::string m = ap_trim(exec(t->pl + "metadata --format '{{artist}} — {{title}}' 2>/dev/null"));
            gtk_label_set_text(GTK_LABEL(t->ls), (m.empty() || m == "—" || m == " —") ? "нічого не грає" : m.c_str());
            bool pl = ap_trim(exec(t->pl + "status 2>/dev/null")) == "Playing";
            if (GtkWidget* bx = gtk_button_get_child(GTK_BUTTON(t->pp))) if (GtkWidget* g = gtk_widget_get_first_child(bx))
                gtk_label_set_text(GTK_LABEL(g), pl ? "\U000F03E4" : "\U000F040A");
            return G_SOURCE_CONTINUE;
        }, new PT{pl, ls, pp}, +[](gpointer d) { delete (PT*)d; });
    }

    // C. Усі програми: список відкритих вікон цієї програми (клік → перейти, ✕ → закрити саме його) і ряд «Процес»
    if (!addr.empty()) {
        (void)fs;
        int shown = 0;
        try {
            for (auto& c : get_clients()) {
                if (to_lower(c.value("class", "")) != to_lower(cls) || shown >= 6) continue;
                shown++;
                std::string a = c.value("address", ""), t = c.value("title", "");
                std::string ws = c.contains("workspace") ? c["workspace"].value("name", "") : "";
                if (ws.rfind("special:", 0) == 0) ws = "сховано"; else ws = "стіл " + ws;
                if (t.empty()) t = name;
                GtkWidget* line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
                GtkWidget* go = gtk_button_new();
                gtk_widget_add_css_class(go, "ap-btn"); gtk_widget_add_css_class(go, "ap-win");
                gtk_widget_set_hexpand(go, TRUE);
                GtkWidget* gb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
                GtkWidget* tl = gtk_label_new(t.c_str());
                gtk_label_set_xalign(GTK_LABEL(tl), 0); gtk_label_set_ellipsize(GTK_LABEL(tl), PANGO_ELLIPSIZE_END);
                gtk_label_set_max_width_chars(GTK_LABEL(tl), 3); gtk_widget_set_hexpand(tl, TRUE);
                GtkWidget* wl = gtk_label_new(ws.c_str()); gtk_widget_add_css_class(wl, "ap-lbl");
                gtk_box_append(GTK_BOX(gb), tl); gtk_box_append(GTK_BOX(gb), wl);
                gtk_button_set_child(GTK_BUTTON(go), gb);
                gtk_widget_set_tooltip_text(go, t.c_str());
                auto* ga = new std::string(a);
                g_signal_connect_data(go, "clicked", G_CALLBACK(+[](GtkButton*, gpointer p) {
                    std::string ad = *(std::string*)p;
                    bool stashed = false;
                    try { for (auto& c : get_clients()) if (c.value("address", "") == ad && c.contains("workspace"))
                        stashed = c["workspace"].value("name", "").rfind("special:", 0) == 0; } catch (...) {}
                    ap_close();
                    if (stashed) stash_restore(ad);
                    else sysui::hypr_request("dispatch focuswindow address:" + ad);   // сам перемкне стіл
                }), ga, +[](gpointer p, GClosure*) { delete (std::string*)p; }, (GConnectFlags)0);
                gtk_box_append(GTK_BOX(line), go);
                GtkWidget* x = gtk_button_new_with_label("✕");
                gtk_widget_add_css_class(x, "ap-btn"); gtk_widget_add_css_class(x, "danger"); gtk_widget_add_css_class(x, "ap-x");
                gtk_widget_set_tooltip_text(x, "Закрити це вікно");
                auto* xa = new std::string(a);
                g_signal_connect_data(x, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer p) {
                    close_window_graceful(*(std::string*)p);
                    if (GtkWidget* ln = gtk_widget_get_parent(GTK_WIDGET(b))) gtk_widget_set_visible(ln, FALSE);
                }), xa, +[](gpointer p, GClosure*) { delete (std::string*)p; }, (GConnectFlags)0);
                gtk_box_append(GTK_BOX(line), x);
                gtk_box_append(GTK_BOX(panel), line);
            }
        } catch (...) {}

        GtkWidget* sp = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0); gtk_widget_add_css_class(sp, "ap-sep");
        gtk_box_append(GTK_BOX(panel), sp);
        GtkWidget* w2 = row(4);
        gtk_box_append(GTK_BOX(w2), ap_mini("\U000F05AD", "Закрити", "Закрити вікно (м'яко)", "danger", [addr](GtkWidget*) { close_window_graceful(addr); ap_close(); }));
        gtk_box_append(GTK_BOX(w2), ap_mini("\U000F0453", "Перезапуск", "Перезапустити програму", "danger", [addr, cls, pid](GtkWidget*) {
            std::string e = find_exec_for_class(cls);
            close_window_graceful(addr);
            struct RS { std::string e; int pid; int n; };
            g_timeout_add(200, +[](gpointer d) -> gboolean {   // чекаємо вихід ≤3 с, тоді запуск
                auto* r = (RS*)d;
                if (r->pid > 0 && kill(r->pid, 0) == 0 && ++r->n < 15) return G_SOURCE_CONTINUE;
                if (!r->e.empty()) launch_app(r->e);
                delete r; return G_SOURCE_REMOVE;
            }, new RS{e, pid, 0});
            ap_close(); }));
        gtk_box_append(GTK_BOX(w2), ap_mini("\U000F0A7A", "Примусово", "Примусово завершити (kill -9; root → pkexec)", "danger", [addr, pid](GtkWidget* b) {
            if (!gtk_widget_has_css_class(b, "armed")) {   // перший клік — «Точно?», другий протягом 2 с — виконати
                gtk_widget_add_css_class(b, "armed"); ap_btn_label(b, "Точно?");
                g_object_ref(b);
                g_timeout_add(2000, +[](gpointer p) -> gboolean {
                    GtkWidget* bb = (GtkWidget*)p; gtk_widget_remove_css_class(bb, "armed"); ap_btn_label(bb, "Примусово"); g_object_unref(bb);
                    return G_SOURCE_REMOVE; }, b);
                return;
            }
            ap_force_kill(pid, addr); ap_close(); }));
        gtk_box_append(GTK_BOX(panel), w2);
        GtkWidget* il = gtk_label_new(ap_proc_info(pid).c_str());
        gtk_widget_add_css_class(il, "ap-lbl"); gtk_label_set_xalign(GTK_LABEL(il), 0.5); gtk_label_set_ellipsize(GTK_LABEL(il), PANGO_ELLIPSIZE_END); gtk_label_set_max_width_chars(GTK_LABEL(il), 3);
        gtk_box_append(GTK_BOX(panel), il);
    } else {
        GtkWidget* r = row(8);
        gtk_box_append(GTK_BOX(r), ap_button("\U000F040A", "Запустити", "accent", [cls](GtkWidget*) {
            std::string e = find_exec_for_class(cls); if (!e.empty()) { lsplash::show(cls, find_icon_for_class(cls), cls, nullptr); launch_app(e); } ap_close(); }));
        gtk_box_append(GTK_BOX(panel), r);
    }
    return panel;
}

static void ap_open(GtkWidget* btn, const std::string& force_cls = "") {
    if (!g_ap_rev) return;
    // повторний ПКМ: док перебудовує кнопки (події вікон), тож порівнюємо ще й за app-id
    static std::string s_ap_id;
    const char* idc = (const char*)g_object_get_data(G_OBJECT(btn), "app-id");
    std::string id = idc ? idc : "";
    if (g_ap_is_open && (g_ap_btn == btn || (!id.empty() && id == s_ap_id))) { s_ap_id.clear(); ap_close(); return; }
    s_ap_id = id;
    ap_load_css();
    mag_reset();
    bool switching = g_ap_is_open && gtk_revealer_get_child_revealed(GTK_REVEALER(g_ap_rev));
    if (g_ap_tick) { g_source_remove(g_ap_tick); g_ap_tick = 0; }
    if (g_ap_close_t) { g_source_remove(g_ap_close_t); g_ap_close_t = 0; }
    g_ap_is_open = true; g_ap_busy = true; g_ap_btn = btn;
    g_ap_open_us = g_get_monotonic_time();
    GtkWidget* panel = ap_build(btn, force_cls);
    g_ap_panel = panel;
    gtk_revealer_set_child(GTK_REVEALER(g_ap_rev), panel);
    gtk_revealer_set_transition_duration(GTK_REVEALER(g_ap_rev), 260);
    gtk_revealer_set_reveal_child(GTK_REVEALER(g_ap_rev), TRUE);
    // вміст проявляється з затримкою 70 мс (CSS), при перемиканні — одразу
    g_timeout_add(switching ? 1 : 16, +[](gpointer p) -> gboolean {
        if (g_ap_is_open && g_ap_panel == p) gtk_widget_add_css_class(GTK_WIDGET(p), "shown");
        return G_SOURCE_REMOVE; }, panel);
    ap_binds(true);
    dock_input_region(true);   // анімація → усе вікно; при перемиканні — по плашці після layout
    if (switching) g_timeout_add(60, +[](gpointer) -> gboolean { dock_input_region(true); return G_SOURCE_REMOVE; }, nullptr);
}

static void actions_attach(GtkWidget* btn) {
    GtkGesture* rc = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(rc), 3);
    g_signal_connect(rc, "pressed", G_CALLBACK(+[](GtkGestureClick* g, int, double, double, gpointer b) {
        gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED); ap_open(GTK_WIDGET(b)); }), btn);
    gtk_widget_add_controller(btn, GTK_EVENT_CONTROLLER(rc));

    GtkGesture* lp = gtk_gesture_long_press_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(lp), 1);
    gtk_gesture_long_press_set_delay_factor(GTK_GESTURE_LONG_PRESS(lp), 0.8);   // ≈0.4 с
    g_signal_connect(lp, "pressed", G_CALLBACK(+[](GtkGestureLongPress*, double, double, gpointer b) {
        g_ap_lp_fired = true; ap_open(GTK_WIDGET(b)); }), btn);
    gtk_widget_add_controller(btn, GTK_EVENT_CONTROLLER(lp));

    GtkGesture* lc = gtk_gesture_click_new();   // новий натиск скидає прапорець «довге утримання вже відпрацювало»
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(lc), 1);
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(lc), GTK_PHASE_CAPTURE);
    g_signal_connect(lc, "pressed", G_CALLBACK(+[](GtkGestureClick*, int, double, double, gpointer) { g_ap_lp_fired = false; }), nullptr);
    gtk_widget_add_controller(btn, GTK_EVENT_CONTROLLER(lc));
}

#include "dock_genie.h"

static void activate(GtkApplication* app, gpointer) {
    sysui::mem_ready();
    load_history();

    for (const auto& snap : load_open_snapshot()) {
        bool already = false;
        for (auto& r : recent_apps) if (r.id == snap.id) { already = true; break; }
        if (!already) recent_apps.insert(recent_apps.begin(), snap);
    }
    if ((int)recent_apps.size() > MAX_RECENT_APPS) recent_apps.resize(MAX_RECENT_APPS);
    save_history();

    g_css_provider = gtk_css_provider_new();
    apply_css();
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(),
        GTK_STYLE_PROVIDER(g_css_provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
    );

    GtkWidget* window = gtk_application_window_new(app);
    haptic::attach(window);
    g_window = window;
    gtk_widget_set_name(window, "dock");

    // Нерозтягуване вікно завжди дорівнює вмісту — інакше після зменшення доку лишались
    // прозорі краї, які перехоплювали кліки внизу екрана.
    gtk_window_set_resizable(GTK_WINDOW(window), FALSE);
    // …але висота стала (запас під панель дій); прозорий верх не ловить кліки — див. dock_input_region
    gtk_widget_set_size_request(window, -1, DOCK_WIN_MIN_H);
    gtk_layer_init_for_window(GTK_WINDOW(window));
    gtk_layer_set_namespace(GTK_WINDOW(window), "dock");
    gtk_layer_set_layer(GTK_WINDOW(window), GTK_LAYER_SHELL_LAYER_TOP);
    
    gtk_layer_set_anchor(GTK_WINDOW(window), GTK_LAYER_SHELL_EDGE_BOTTOM, TRUE);
    gtk_layer_set_margin(GTK_WINDOW(window), GTK_LAYER_SHELL_EDGE_BOTTOM, 0); 
    gtk_layer_set_exclusive_zone(GTK_WINDOW(window), 0); 

    GtkWidget* apps_scrolled = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(apps_scrolled), GTK_POLICY_NEVER, GTK_POLICY_NEVER);
    gtk_scrolled_window_set_max_content_width(GTK_SCROLLED_WINDOW(apps_scrolled), 1300); 
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(apps_scrolled), TRUE);

    GtkWidget* apps_container = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    
    GtkWidget* dock_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(dock_box, "dock-content");
    gtk_widget_set_valign(dock_box, GTK_ALIGN_END);

    GtkWidget* recent_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(recent_box, "dock-content");
    gtk_widget_set_valign(recent_box, GTK_ALIGN_END);
    gtk_widget_set_visible(recent_box, FALSE);

    // Власний layout для збільшення іконок
    gtk_widget_set_layout_manager(dock_box, gtk_custom_layout_new(nullptr, mag_measure, mag_allocate));
    gtk_widget_set_layout_manager(recent_box, gtk_custom_layout_new(nullptr, mag_measure, mag_allocate));
    g_mag_boxes[0] = dock_box;
    g_mag_boxes[1] = recent_box;
    gtk_box_append(GTK_BOX(apps_container), dock_box);
    gtk_box_append(GTK_BOX(apps_container), recent_box);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(apps_scrolled), apps_container);
    // Збільшені іконки малюються вище за межі доку — нічого не повинно їх обрізати
    gtk_widget_set_overflow(apps_scrolled, GTK_OVERFLOW_VISIBLE);
    if (GtkWidget* vp = gtk_scrolled_window_get_child(GTK_SCROLLED_WINDOW(apps_scrolled))) gtk_widget_set_overflow(vp, GTK_OVERFLOW_VISIBLE);

    GtkWidget* ws_label = gtk_label_new(" 1");
    gtk_widget_add_css_class(ws_label, "ws-label");
    GtkWidget* ws_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(ws_box, "sys-monitor");
    gtk_widget_set_valign(ws_box, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(ws_box), ws_label);

    GtkWidget* cpu_label = gtk_label_new(" 0%");
    GtkWidget* ram_label = gtk_label_new(" 0%");
    gtk_widget_add_css_class(cpu_label, "sys-text");
    gtk_widget_add_css_class(ram_label, "sys-text");
    GtkWidget* sys_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_add_css_class(sys_box, "sys-monitor");
    gtk_widget_set_valign(sys_box, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(sys_box), cpu_label);
    gtk_box_append(GTK_BOX(sys_box), ram_label);

    GtkWidget* wrapper = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(wrapper, "dock-row");
    gtk_widget_set_valign(wrapper, GTK_ALIGN_END);
    gtk_widget_set_halign(wrapper, GTK_ALIGN_CENTER);
    // плашка доку = вертикальний стовпчик: зверху панель дій (ревілер, згорнута), знизу ряд іконок.
    // Розкриття ревілера → та сама плашка росте вгору, ряд іконок не рухається.
    GtkWidget* plate = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(plate, "dock-wrapper");
    gtk_widget_set_valign(plate, GTK_ALIGN_END);
    g_ap_rev = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(g_ap_rev), GTK_REVEALER_TRANSITION_TYPE_SLIDE_UP);
    gtk_revealer_set_transition_duration(GTK_REVEALER(g_ap_rev), 260);
    gtk_revealer_set_reveal_child(GTK_REVEALER(g_ap_rev), FALSE);
    g_signal_connect(g_ap_rev, "notify::child-revealed", G_CALLBACK(+[](GObject*, GParamSpec*, gpointer) {
        bool rv = gtk_revealer_get_child_revealed(GTK_REVEALER(g_ap_rev));
        // region оновлюємо після layout (idle), коли плашка вже має кінцеву висоту
        g_idle_add(+[](gpointer) -> gboolean { dock_input_region(true); return G_SOURCE_REMOVE; }, nullptr);
        if (rv) return;
        if (!g_ap_is_open) { gtk_revealer_set_child(GTK_REVEALER(g_ap_rev), nullptr); g_ap_panel = nullptr; g_ap_busy = false; }
    }), nullptr);
    g_ap_plate = plate;
    g_timeout_add(100, dock_plate_export, nullptr);
    gtk_box_append(GTK_BOX(plate), g_ap_rev);
    gtk_box_append(GTK_BOX(plate), wrapper);

    gtk_box_append(GTK_BOX(wrapper), apps_scrolled);
    gtk_box_append(GTK_BOX(wrapper), make_sep());
    gtk_box_append(GTK_BOX(wrapper), ws_box);
    // Недавні файли — біля індикатора воркспейсу
    g_files_sep = make_sep();
    g_files_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_valign(g_files_box, GTK_ALIGN_END);
    gtk_widget_set_layout_manager(g_files_box, gtk_custom_layout_new(nullptr, mag_measure, mag_allocate));
    gtk_widget_set_overflow(g_files_box, GTK_OVERFLOW_VISIBLE);
    g_mag_boxes[2] = g_files_box;
    gtk_widget_set_visible(g_files_sep, FALSE);
    gtk_widget_set_visible(g_files_box, FALSE);
    gtk_box_append(GTK_BOX(wrapper), g_files_sep);
    gtk_box_append(GTK_BOX(wrapper), g_files_box);
    g_sys_sep = make_sep();
    gtk_box_append(GTK_BOX(wrapper), g_sys_sep);
#if 0   // кнопку «Сховище» прибрано з доку — простір відкривається Super+A
    {   // кнопка «Сховище»
        GtkWidget* sb = gtk_button_new();
        gtk_widget_add_css_class(sb, "dock-item"); gtk_widget_add_css_class(sb, "stash-btn");
        GtkWidget* gl = gtk_label_new("\U000F0570");   // nf-md-view-grid
        gtk_widget_add_css_class(gl, "stash-glyph");
        gtk_button_set_child(GTK_BUTTON(sb), gl);
        gtk_widget_set_tooltip_text(sb, "Сховище — сховані вікна і ярлики (Super+A)");
        gtk_widget_set_valign(sb, GTK_ALIGN_CENTER);
        g_signal_connect(sb, "clicked", GCB(+[](GtkButton*, gpointer) { stash_toggle(); }), nullptr);
        gtk_box_append(GTK_BOX(wrapper), sb);
    }
#endif
    g_sys_box = sys_box;
    gtk_box_append(GTK_BOX(wrapper), sys_box);
    g_unix_signal_add(SIGUSR1, [](gpointer) -> gboolean { stash_toggle(); return G_SOURCE_CONTINUE; }, nullptr);
    // панель дій: SIGWINCH = клік (bindn ЛКМ/ПКМ), SIGHUP = Esc; бінди, що лишились від попереднього доку, — зняти
    g_unix_signal_add(SIGWINCH, ap_on_click_sig, nullptr);
    g_unix_signal_add(SIGHUP, [](gpointer) -> gboolean { if (g_ap_is_open) ap_close(); return G_SOURCE_CONTINUE; }, nullptr);
    g_ap_binds_on = true; ap_binds(false);
    // SIGUSR2: Alt+Tab (ignis/switcher.py) просить повернути сховане вікно на стіл; адреса — у $XDG_RUNTIME_DIR/mgos-dock-restore
    g_unix_signal_add(SIGUSR2, [](gpointer) -> gboolean {
        const char* rd = getenv("XDG_RUNTIME_DIR");
        std::ifstream f(std::string(rd ? rd : "/tmp") + "/mgos-dock-restore");
        std::string addr; if (f >> addr) stash_restore(addr);
        return G_SOURCE_CONTINUE;
    }, nullptr);

    GtkEventController* scroll_controller = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
    gtk_event_controller_set_propagation_phase(scroll_controller, GTK_PHASE_CAPTURE);
    g_signal_connect(scroll_controller, "scroll", G_CALLBACK(on_dock_scroll), apps_scrolled);
    gtk_widget_add_controller(wrapper, scroll_controller);

    GtkWidget* revealer = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(revealer), GTK_REVEALER_TRANSITION_TYPE_NONE);
    gtk_revealer_set_transition_duration(GTK_REVEALER(revealer), 0);
    gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), TRUE);
    gtk_revealer_set_child(GTK_REVEALER(revealer), plate);

    gtk_widget_set_overflow(revealer, GTK_OVERFLOW_VISIBLE);
    gtk_widget_set_overflow(wrapper, GTK_OVERFLOW_VISIBLE);
    gtk_widget_set_overflow(plate, GTK_OVERFLOW_VISIBLE);
    GtkWidget* outer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    g_outer = outer;
    gtk_widget_set_valign(outer, GTK_ALIGN_END);
    g_icon_size = sysui::settings().dock_icon_size;
    gtk_widget_set_margin_top(outer, mag_headroom());   // місце над доком для збільшених іконок

    // Курсор над доком → збільшення
    g_mag_window = window;
    GtkEventController* mag_motion = gtk_event_controller_motion_new();
    g_signal_connect(mag_motion, "motion", G_CALLBACK(+[](GtkEventControllerMotion*, double x, double y, gpointer) {
        g_pointer_in = !g_ap_is_open; g_px = x; g_py = y; mag_kick();   // панель відкрита → без збільшення іконок
    }), nullptr);
    g_signal_connect(mag_motion, "leave", G_CALLBACK(+[](GtkEventControllerMotion*, gpointer) {
        g_pointer_in = false; mag_kick();
    }), nullptr);
    gtk_widget_add_controller(window, mag_motion);
    g_signal_connect(window, "unmap", G_CALLBACK(+[](GtkWidget*, gpointer) { mag_reset(); }), nullptr);
    g_signal_connect(window, "map", G_CALLBACK(+[](GtkWidget*, gpointer) {
        mag_reset(); g_ir_last = -2;
        g_idle_add(+[](gpointer) -> gboolean { dock_input_region(true); return G_SOURCE_REMOVE; }, nullptr);
    }), nullptr);
    gtk_widget_set_halign(outer, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(outer), revealer);

    GtkWidget* dummy = gtk_drawing_area_new();
    gtk_widget_set_size_request(dummy, 1, 1);
    gtk_box_append(GTK_BOX(outer), dummy);

    // запечений блюр під плашкою доку (центрований по горизонталі, притиснутий до низу)
    gtk_window_set_child(GTK_WINDOW(window), sysui::bb::underlay(window, outer, "dock", 22,
        [plate](std::vector<GtkWidget*>& v) { v.push_back(plate); }, true, true));
    // Вікно доку має СТАЛУ висоту, тож area блюру не отримує "resize" при рості/закритті панелі дій →
    // запечений блюр лишався розміру розкритої панелі. Перемальовуємо його кожен кадр лише поки триває анімація.
    {
        GtkWidget* ov = gtk_window_get_child(GTK_WINDOW(window));
        GtkWidget* barea = ov ? gtk_widget_get_first_child(ov) : nullptr;
        if (barea && g_ap_rev) {
            g_object_set_data(G_OBJECT(g_ap_rev), "blur-area", barea);
            auto kick = +[](GObject* o, GParamSpec*, gpointer) {
                GtkWidget* a = (GtkWidget*)g_object_get_data(o, "blur-area");
                if (!a) return;
                gtk_widget_queue_draw(a);
                gint64 until = g_get_monotonic_time() + 800000;
                g_object_set_data(o, "blur-until", GSIZE_TO_POINTER((gsize)until));
                if (g_object_get_data(o, "blur-tick")) return;
                g_object_set_data(o, "blur-tick", GINT_TO_POINTER(1));
                gtk_widget_add_tick_callback(a, [](GtkWidget* w, GdkFrameClock*, gpointer ro) -> gboolean {
                    gtk_widget_queue_draw(w);
                    gint64 u = (gint64)(gsize)g_object_get_data(G_OBJECT(ro), "blur-until");
                    if (g_get_monotonic_time() < u) return G_SOURCE_CONTINUE;
                    g_object_set_data(G_OBJECT(ro), "blur-tick", nullptr);
                    return G_SOURCE_REMOVE;
                }, o, nullptr);
            };
            g_signal_connect(g_ap_rev, "notify::reveal-child", G_CALLBACK(kick), nullptr);
            g_signal_connect(g_ap_rev, "notify::child-revealed", G_CALLBACK(kick), nullptr);
        }
    }

    auto* state = new DockState();
    state->dock_box   = dock_box;
    state->recent_box = recent_box;
    state->ws_label   = ws_label;
    state->cpu_label  = cpu_label;
    state->ram_label  = ram_label;
    state->revealer   = revealer;
    state->window     = window;
    g_dock_state = state;
    g_ws_label = ws_label;

    update_dock(state);
    update_workspace(ws_label);
    files_init();

    auto* sw = new SysWidgets{cpu_label, ram_label, window};
    g_sw = sw;
    update_sysmon(sw);
    g_timeout_add_seconds(5, update_sysmon, sw);

    auto* ahd = new AutohideData{revealer, window};
    g_timeout_add(150, check_autohide, ahd);

    auto* twd = new ThemeWatchData{window};
    check_theme(twd);  
    reload_wal_timer(nullptr);
    sysui::on_theme_change([twd]() {
        check_theme(twd);
        reload_wal_timer(nullptr);
    });

    gtk_window_present(GTK_WINDOW(window));
    genie::init();   // три пальці вниз → вікно в док
    cards_load(); cards_schedule();   // простір: картки вікон (вікна, що вже там, стають картками)
}

// ===================== MAIN =====================

// Haptic для drag/resize вікон: Hyprland не шле подій під час перетягування, тому після activewindow>>
// на ≤1.2 с (поки нічого не змінилось) / доки вікно рухається опитуємо його at/size раз на 80 мс.
// Не демон: таймер сам зупиняється; працює лише коли haptic ui:true.
struct WinPoll { int x = 0, y = 0, w = 0, h = 0, idle = 0, polls = 0; bool moved = false; bool have = false; };
static WinPoll* g_wpoll = nullptr;
static gboolean win_poll_cb(gpointer) {
    WinPoll* p = g_wpoll;
    int x, y, w, h;
    try {
        json aw = json::parse(sysui::hypr_request("j/activewindow"));
        if (!aw.contains("at") || !aw.contains("size") || aw.value("fullscreen", 0) != 0) throw 1;
        x = aw["at"][0]; y = aw["at"][1]; w = aw["size"][0]; h = aw["size"][1];
    } catch (...) { delete p; g_wpoll = nullptr; return G_SOURCE_REMOVE; }
    ++p->polls;
    if (!p->have) { p->x = x; p->y = y; p->w = w; p->h = h; p->have = true; return G_SOURCE_CONTINUE; }
    if (x != p->x || y != p->y || w != p->w || h != p->h) {
        bool resize = (w != p->w || h != p->h);
        p->x = x; p->y = y; p->w = w; p->h = h; p->idle = 0; p->moved = true;
        haptic::pattern(resize ? "resize_tick" : "drag_tick");
    } else {
        ++p->idle;
        if ((p->moved && p->idle >= 4) || (!p->moved && p->polls > 15)) {
            if (p->moved) haptic::pattern("drop");
            delete p; g_wpoll = nullptr; return G_SOURCE_REMOVE;
        }
    }
    return G_SOURCE_CONTINUE;
}
static void win_poll_start() {
    if (g_wpoll || !haptic::enabled()) return;
    g_wpoll = new WinPoll();
    g_timeout_add(80, win_poll_cb, nullptr);
}

void listen_hyprland_ipc_dock() {
    std::string xdg = getenv("XDG_RUNTIME_DIR") ? getenv("XDG_RUNTIME_DIR") : "";
    std::string sig = getenv("HYPRLAND_INSTANCE_SIGNATURE") ? getenv("HYPRLAND_INSTANCE_SIGNATURE") : "";
    if (xdg.empty() || sig.empty()) return;
    
    std::string socket_path = xdg + "/hypr/" + sig + "/.socket2.sock";
    
    while (true) {
        int sock = socket(AF_UNIX, SOCK_STREAM, 0);
        if (sock < 0) { sleep(1); continue; }
        
        struct sockaddr_un addr;
        memset(&addr, 0, sizeof(addr));
        addr.sun_family = AF_UNIX;
        strncpy(addr.sun_path, socket_path.c_str(), sizeof(addr.sun_path) - 1);
        
        if (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
            close(sock);
            sleep(1);
            continue;
        }
        
        char buffer[1024];
        std::string leftover;
        while (true) {
            int bytes = read(sock, buffer, sizeof(buffer) - 1);
            if (bytes <= 0) break; // Disconnected
            
            buffer[bytes] = '\0';
            std::string data = leftover + buffer;
            leftover = "";
            
            size_t pos = 0;
            while ((pos = data.find('\n')) != std::string::npos) {
                std::string line = data.substr(0, pos);
                data.erase(0, pos + 1);
                
                if (line.find("activespecial>>") == 0) {   // activespecial>>special:mgos-dock,eDP-1  /  activespecial>>,eDP-1
                    bool open = line.find(std::string(">>") + DOCK_STASH + ",") != std::string::npos;
                    g_special_evt_us = g_get_monotonic_time();   // з цього моменту Hyprland анімує простір — шар карток іде в ногу
                    g_idle_add(open ? (GSourceFunc)[](gpointer) -> gboolean { stash_on_special(true); return G_SOURCE_REMOVE; }
                                    : (GSourceFunc)[](gpointer) -> gboolean { stash_on_special(false); return G_SOURCE_REMOVE; }, nullptr);
                }
                if (line.find("movewindowv2>>") == 0) {   // movewindowv2>>ADDR,WSID,WSNAME
                    std::string rest = line.substr(14);
                    size_t c1 = rest.find(','), c2 = c1 == std::string::npos ? c1 : rest.find(',', c1 + 1);
                    if (c2 != std::string::npos) {
                        auto* mv = new std::pair<std::string, std::string>("0x" + rest.substr(0, c1), rest.substr(c2 + 1));
                        g_idle_add([](gpointer d) -> gboolean { auto* p = (std::pair<std::string, std::string>*)d; cards_on_move(p->first, p->second); delete p; return G_SOURCE_REMOVE; }, mv);
                    }
                    if (c2 != std::string::npos && rest.substr(c2 + 1) == DOCK_STASH) {
                        std::string* addr = new std::string("0x" + rest.substr(0, c1));
                        g_idle_add([](gpointer d) -> gboolean { stash_compress_later(*(std::string*)d); delete (std::string*)d; return G_SOURCE_REMOVE; }, addr);
                    }
                }
                if (line.find("workspace>>") == 0)
                    g_idle_add([](gpointer) -> gboolean { haptic::pattern("workspace"); return G_SOURCE_REMOVE; }, nullptr);
                if (line.find("activewindow>>") == 0)
                    g_idle_add([](gpointer) -> gboolean { win_poll_start(); return G_SOURCE_REMOVE; }, nullptr);
                if (line.find("configreloaded>>") == 0)   // анімації могли змінитись — перечитаємо при наступній появі простору
                    g_idle_add([](gpointer) -> gboolean { g_anims_known = false; return G_SOURCE_REMOVE; }, nullptr);
                if (line.find("closewindow>>") == 0) {   // закрили вікно з простору → картки зсуваються
                    std::string* a = new std::string("0x" + line.substr(13));
                    g_idle_add([](gpointer d) -> gboolean { cards_on_close(*(std::string*)d); delete (std::string*)d; return G_SOURCE_REMOVE; }, a);
                }
                if (line.find("openwindow>>") == 0) {   // openwindow>>ADDR,WS,CLASS,TITLE → можливо, це запуск з доку
                    std::string r = line.substr(12);
                    size_t c1 = r.find(','), c2 = c1 == std::string::npos ? c1 : r.find(',', c1 + 1),
                           c3 = c2 == std::string::npos ? c2 : r.find(',', c2 + 1);
                    if (c3 != std::string::npos) {
                        auto* ev = new std::array<std::string, 3>{"0x" + r.substr(0, c1), r.substr(c1 + 1, c2 - c1 - 1), r.substr(c2 + 1, c3 - c2 - 1)};
                        g_idle_add_full(G_PRIORITY_HIGH, [](gpointer d) -> gboolean {
                            auto* e = (std::array<std::string, 3>*)d; lsplash::on_open((*e)[0], (*e)[2]); genie::grow_on_open((*e)[0], (*e)[1], (*e)[2]); delete e; return G_SOURCE_REMOVE;
                        }, ev, nullptr);
                    }
                }
                if (line.find("openwindow>>") == 0 && line.find(std::string(",") + DOCK_STASH + ",") != std::string::npos)
                    g_idle_add([](gpointer) -> gboolean { cards_schedule(); return G_SOURCE_REMOVE; }, nullptr);   // відкрили програму просто в просторі
                if (line.find("workspace>>") == 0 || line.find("activewindow>>") == 0 || line.find("closewindow>>") == 0 || line.find("openwindow>>") == 0 || line.find("fullscreen>>") == 0 || line.find("movewindowv2>>") == 0) {
                    g_idle_add([](gpointer) -> gboolean {
                        if (g_dock_state) update_dock(g_dock_state);
                        if (g_ws_label) update_workspace(g_ws_label);
                        return G_SOURCE_REMOVE;
                    }, nullptr);
                }
            }
            leftover = data;
        }
        close(sock);
        sleep(1);
    }
}

static void on_splash_req(GFileMonitor*, GFile* f, GFile*, GFileMonitorEvent ev, gpointer) {
            if (ev != G_FILE_MONITOR_EVENT_CHANGES_DONE_HINT) return;
            char* c = nullptr; gsize n = 0;
            if (!g_file_load_contents(f, nullptr, &c, &n, nullptr, nullptr)) return;
            std::string line(c, n); g_free(c);
            if (line.empty()) return;
            while (!line.empty() && line.back() == '\n') line.pop_back();
            size_t a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1);
            if (b == std::string::npos) return;
            std::string cls = line.substr(0, a), ic = line.substr(a + 1, b - a - 1), tt = line.substr(b + 1);
            if (ic.empty() || !icon_displayable(ic)) ic = find_icon_for_class(cls);
            lsplash::show(cls, ic, tt, nullptr);
        }
int main(int argc, char** argv) {
    // Ігноруємо SIGPIPE щоб не крашитись від дочірніх процесів
    sysui::mem_init();
    signal(SIGPIPE, SIG_IGN);

    // Завантажуємо всі .desktop файли один раз при старті
    load_desktop_db();

    std::thread ipc_thread(listen_hyprland_ipc_dock);
    ipc_thread.detach();
    
    std::thread cursor_thread(poll_cursor_thread);
    cursor_thread.detach();

    {   // запит заставки від Runner: $XDG_RUNTIME_DIR/mgos-splash-req = «class\ticon\ttitle» (подієво, без опитування)
        const char* xr = getenv("XDG_RUNTIME_DIR");
        std::string rp = std::string(xr ? xr : "/tmp") + "/mgos-splash-req";
        std::ofstream(rp, std::ios::app).close();
        GFile* gf = g_file_new_for_path(rp.c_str());
        GFileMonitor* mon = g_file_monitor_file(gf, G_FILE_MONITOR_NONE, nullptr, nullptr);
        if (mon) g_signal_connect(mon, "changed", G_CALLBACK(on_splash_req), nullptr);
    }
    GtkApplication* app = gtk_application_new("com.megumin.dock", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), nullptr);
    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}