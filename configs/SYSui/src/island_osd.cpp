// island_osd.cpp — «Острів» (Dynamic Island) у складі osd_hub:
//   - Мікрофон on/off (island.sock: "mic" / "mic 0|1")
//   - Caps Lock on/off (island.sock: "caps" / "caps 0|1", читає hyprctl j/devices або sysfs)
//   - Батарея: підключення/відключення зарядки та низький заряд (UPower D-Bus + повільний sysfs >=15с)
//   - «Знімок збережено» після grim (island.sock: "shot")
//   - Пружна анімація розширення/згортання плашки (damped spring) + стиль SYSui (dark/light + accent)
// Підключається в osd_hub.cpp у namespace isl.

static GtkWidget *g_win = nullptr, *g_stage = nullptr, *g_pill = nullptr, *g_content = nullptr;
static GtkWidget *g_icon_wrap = nullptr, *g_icon = nullptr, *g_title = nullptr, *g_sub = nullptr, *g_badge = nullptr;
static GtkCssProvider* g_css = nullptr;
static guint g_hide = 0;
static guint g_tick = 0;

// Стан пружинної анімації
static double g_cur_w = 48.0, g_vel_w = 0.0, g_target_w = 220.0;
static double g_cur_alpha = 0.0, g_target_alpha = 1.0;
static bool g_collapsing = false;
static gint64 g_last_us = 0;

// ================= SYSFS / КОМАНДИ =================
static std::string exec_cmd(const std::string& cmd) {
    FILE* pipe = popen(cmd.c_str(), "r");
    if (!pipe) return "";
    char buf[128];
    std::string res;
    while (fgets(buf, sizeof(buf), pipe)) res += buf;
    pclose(pipe);
    while (!res.empty() && (res.back() == '\n' || res.back() == '\r')) res.pop_back();
    return res;
}

static std::string read_line(const std::string& p) {
    std::ifstream f(p);
    std::string s;
    std::getline(f, s);
    return s;
}

static std::string find_dir(const char* base, const char* needle) {
    std::string found;
    if (DIR* d = opendir(base)) {
        while (dirent* e = readdir(d)) {
            if (e->d_name[0] == '.') continue;
            if (!needle || strstr(e->d_name, needle)) { found = std::string(base) + "/" + e->d_name; break; }
        }
        closedir(d);
    }
    return found;
}

static const std::string& bat_dir() { static std::string d = find_dir("/sys/class/power_supply", "BAT"); return d; }
static const std::string& adp_dir() { static std::string d = find_dir("/sys/class/power_supply", "ADP"); return d; }
static const std::string& caps_dir() { static std::string d = find_dir("/sys/class/leds", "capslock"); return d; }

// ================= CSS =================
static void apply_css() {
    if (!g_css) return;
    static long long last_stamp = -1;
    static std::string last_scheme;
    long long st = sysui::theme_stamp();
    std::string sc = sysui::color_scheme();
    if (st == last_stamp && sc == last_scheme) return;
    last_stamp = st;
    last_scheme = sc;

    std::string accent = sysui::accent_ui();
    bool light = sysui::is_light_theme();
    std::string bg = light ? "rgba(245, 245, 245, 0.78)"
                           : sysui::rgba(sysui::wal_color("--background", "#141414"), 0.62);
    std::string fg = light ? "#1a1a1a" : sysui::wal_color("--foreground", "#ffffff");
    std::string sub = light ? "rgba(26, 26, 26, 0.68)" : sysui::rgba(fg, 0.70);
    std::string brd = light ? "rgba(0, 0, 0, 0.12)" : sysui::rgba(accent, 0.30);
    std::string wrap_bg = light ? "rgba(0, 0, 0, 0.06)" : "rgba(255, 255, 255, 0.08)";

    std::string css = R"(
window { background: transparent; }
* { font-family: "JetBrainsMono Nerd Font", "SF Pro Display", sans-serif; outline: none; border: none; }

.isl-stage { background: transparent; }

.isl-pill {
    background-color: )" + bg + R"(;
    border: 1px solid )" + brd + R"(;
    border-radius: 24px;
    padding: 0 14px 0 8px;
    min-height: 48px;
    box-shadow: 0 6px 20px rgba(0, 0, 0, 0.28);
}

.isl-icon-wrap {
    min-width: 32px;
    min-height: 32px;
    border-radius: 16px;
    background-color: )" + wrap_bg + R"(;
    margin-right: 10px;
}

.isl-icon {
    font-size: 16px;
    color: )" + accent + R"(;
}

.isl-title {
    color: )" + fg + R"(;
    font-size: 13px;
    font-weight: 700;
}

.isl-sub {
    color: )" + sub + R"(;
    font-size: 11px;
    font-weight: 500;
}

.isl-badge {
    font-size: 11px;
    font-weight: 800;
    padding: 2px 8px;
    border-radius: 10px;
    margin-left: 10px;
    color: )" + accent + R"(;
    background-color: )" + sysui::rgba(accent, 0.18) + R"(;
}

.isl-pill.isl-ok .isl-icon   { color: #a6e3a1; }
.isl-pill.isl-ok .isl-badge  { color: #a6e3a1; background-color: rgba(166, 227, 161, 0.18); }

.isl-pill.isl-warn .isl-icon  { color: #fab387; }
.isl-pill.isl-warn .isl-badge { color: #fab387; background-color: rgba(250, 179, 135, 0.18); }

.isl-pill.isl-err .isl-icon   { color: #f38ba8; }
.isl-pill.isl-err .isl-badge  { color: #f38ba8; background-color: rgba(243, 139, 168, 0.18); }

.isl-pill.isl-dim .isl-icon   { color: )" + sub + R"(; }
.isl-pill.isl-dim .isl-badge  { color: )" + sub + R"(; background-color: )" + wrap_bg + R"(; }
)";
    gtk_css_provider_load_from_string(g_css, css.c_str());
}

// ================= ПРУЖИННА АНІМАЦІЯ =================
static gboolean spring_tick(GtkWidget*, GdkFrameClock*, gpointer) {
    gint64 now = g_get_monotonic_time();
    double dt = g_last_us > 0 ? (now - g_last_us) / 1000000.0 : 0.016;
    g_last_us = now;
    dt = std::clamp(dt, 0.001, 0.033);

    double dest_w = g_collapsing ? 48.0 : g_target_w;
    // Затухаюча пружина (ζ ≈ 0.62 — живий перебіг Dynamic Island)
    constexpr double K = 380.0;
    constexpr double C = 24.0;
    double acc = K * (dest_w - g_cur_w) - C * g_vel_w;
    g_vel_w += acc * dt;
    g_cur_w += g_vel_w * dt;

    double alpha_rate = g_collapsing ? 13.0 : 18.0;
    g_cur_alpha += (g_target_alpha - g_cur_alpha) * std::min(1.0, dt * alpha_rate);

    int w_px = std::clamp((int)std::lround(g_cur_w), 48, 336);
    gtk_widget_set_size_request(g_pill, w_px, 48);
    gtk_widget_set_opacity(g_pill, std::clamp(g_cur_alpha, 0.0, 1.0));

    double c_op = std::clamp((g_cur_w - 78.0) / std::max(40.0, g_target_w - 78.0), 0.0, 1.0);
    if (g_collapsing) c_op = std::min(c_op, std::clamp(g_cur_alpha * 1.3, 0.0, 1.0));
    gtk_widget_set_opacity(g_content, c_op);

    bool settled = std::abs(dest_w - g_cur_w) < 0.6 && std::abs(g_vel_w) < 4.0 && std::abs(g_target_alpha - g_cur_alpha) < 0.02;
    if (settled) {
        g_cur_w = dest_w;
        g_vel_w = 0.0;
        g_cur_alpha = g_target_alpha;
        gtk_widget_set_size_request(g_pill, (int)std::lround(dest_w), 48);
        gtk_widget_set_opacity(g_pill, g_target_alpha);
        gtk_widget_set_opacity(g_content, g_collapsing ? 0.0 : 1.0);
        if (g_collapsing) gtk_widget_set_visible(g_win, FALSE);
        g_tick = 0;
        g_last_us = 0;
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

static void start_spring() {
    if (!sysui::settings().animations) {
        if (g_tick) { gtk_widget_remove_tick_callback(g_pill, g_tick); g_tick = 0; }
        g_last_us = 0;
        if (g_collapsing) {
            gtk_widget_set_visible(g_win, FALSE);
        } else {
            g_cur_w = g_target_w; g_vel_w = 0.0; g_cur_alpha = 1.0;
            gtk_widget_set_size_request(g_pill, (int)std::lround(g_target_w), 48);
            gtk_widget_set_opacity(g_pill, 1.0);
            gtk_widget_set_opacity(g_content, 1.0);
        }
        return;
    }
    if (!g_tick) {
        g_last_us = g_get_monotonic_time();
        g_tick = gtk_widget_add_tick_callback(g_pill, spring_tick, nullptr, nullptr);
    }
}

static void show_island(const char* icon, const std::string& title, const std::string& sub,
                        const std::string& badge, const char* tone_cls, int hold_ms = 2200) {
    apply_css();

    for (const char* c : {"isl-ok", "isl-warn", "isl-err", "isl-dim"})
        gtk_widget_remove_css_class(g_pill, c);
    if (tone_cls && *tone_cls) gtk_widget_add_css_class(g_pill, tone_cls);

    gtk_label_set_text(GTK_LABEL(g_icon), icon);
    gtk_label_set_text(GTK_LABEL(g_title), title.c_str());

    if (sub.empty()) {
        gtk_widget_set_visible(g_sub, FALSE);
    } else {
        gtk_label_set_text(GTK_LABEL(g_sub), sub.c_str());
        gtk_widget_set_visible(g_sub, TRUE);
    }

    if (badge.empty()) {
        gtk_widget_set_visible(g_badge, FALSE);
    } else {
        gtk_label_set_text(GTK_LABEL(g_badge), badge.c_str());
        gtk_widget_set_visible(g_badge, TRUE);
    }

    int mn = 0, nat = 0;
    gtk_widget_measure(g_content, GTK_ORIENTATION_HORIZONTAL, -1, &mn, &nat, nullptr, nullptr);
    g_target_w = std::clamp(nat + 24, 175, 326);

    bool was_vis = gtk_widget_get_visible(g_win);
    g_collapsing = false;
    g_target_alpha = 1.0;

    if (!was_vis) {
        g_cur_w = 48.0;
        g_vel_w = 220.0;
        g_cur_alpha = 0.0;
        gtk_widget_set_size_request(g_pill, 48, 48);
        gtk_widget_set_opacity(g_pill, 0.0);
        gtk_widget_set_opacity(g_content, 0.0);
        gtk_widget_set_visible(g_win, TRUE);
        gtk_window_present(GTK_WINDOW(g_win));
    } else {
        g_vel_w += 110.0;
    }

    start_spring();

    if (g_hide) g_source_remove(g_hide);
    g_hide = g_timeout_add(hold_ms, [](gpointer) -> gboolean {
        g_hide = 0;
        g_collapsing = true;
        g_target_alpha = 0.0;
        start_spring();
        return G_SOURCE_REMOVE;
    }, nullptr);
}

// ================= ПОДІЇ: MIC / CAPS / SHOT / BAT =================
static void show_mic(int force_state = -1) {
    bool muted = false;
    if (force_state >= 0) {
        muted = (force_state == 0);
    } else {
        std::string out = exec_cmd("wpctl get-volume @DEFAULT_AUDIO_SOURCE@ 2>/dev/null");
        muted = (out.find("[MUTED]") != std::string::npos);
    }
    if (muted) {
        show_island("\U000F036D", "Мікрофон", "Вимкнено", "OFF", "isl-err");
    } else {
        show_island("\U000F036C", "Мікрофон", "Увімкнено", "ON", nullptr);
    }
}

static bool read_caps_state() {
    try {
        auto j = nlohmann::json::parse(sysui::hypr_request("j/devices"));
        if (j.contains("keyboards") && j["keyboards"].is_array()) {
            for (auto& k : j["keyboards"]) {
                if (k.value("main", false)) return k.value("capsLock", false);
            }
            for (auto& k : j["keyboards"]) {
                if (k.value("capsLock", false)) return true;
            }
        }
    } catch (...) {}
    if (!caps_dir().empty()) {
        std::string s = read_line(caps_dir() + "/brightness");
        if (!s.empty()) return atoi(s.c_str()) > 0;
    }
    return false;
}

static void show_caps(int force_state = -1) {
    bool on = (force_state >= 0) ? (force_state > 0) : read_caps_state();
    if (on) {
        show_island("\U000F0A9B", "Caps Lock", "Великі літери", "ON", nullptr);
    } else {
        show_island("\U000F0A9B", "Caps Lock", "Вимкнено", "OFF", "isl-dim");
    }
}

static void show_shot() {
    show_island("\U000F0100", "Знімок збережено", "", "✓", nullptr, 2400);
}

// ================= БАТАРЕЯ (UPower D-Bus + >=15с sysfs) =================
static int g_bat_last_chg = -1;
static int g_bat_last_pct = -1;
static int g_low_warned = 0;   // 0 = не попереджено, 15 = <=15%, 5 = <=5%

static void read_bat_sysfs(int& pct, bool& charging) {
    pct = 100;
    charging = false;
    if (!bat_dir().empty()) {
        std::string cap = read_line(bat_dir() + "/capacity");
        if (!cap.empty()) pct = std::clamp(atoi(cap.c_str()), 0, 100);
        std::string st = read_line(bat_dir() + "/status");
        if (st == "Charging" || st == "Full") charging = true;
    }
    if (!charging && !adp_dir().empty()) {
        std::string on = read_line(adp_dir() + "/online");
        if (!on.empty() && atoi(on.c_str()) > 0) charging = true;
    }
}

static void show_bat_status(int, bool, bool) {
    // показує ЧОРНИЙ острів зверху (mgos-kosd), а не окрему бульбашку
    g_spawn_command_line_async("/home/doki/.local/bin/mgos-island bat", nullptr);
}

static void bat_check(bool notify) {
    if (bat_dir().empty() && adp_dir().empty()) return;
    int pct = 100;
    bool chg = false;
    read_bat_sysfs(pct, chg);

    if (!notify) {
        g_bat_last_chg = chg ? 1 : 0;
        g_bat_last_pct = pct;
        if (chg || pct > 18) g_low_warned = 0;
        else if (pct <= 5) g_low_warned = 5;
        else if (pct <= 15) g_low_warned = 15;
        return;
    }

    if (g_bat_last_chg != (chg ? 1 : 0)) {
        g_bat_last_chg = chg ? 1 : 0;
        g_bat_last_pct = pct;
        if (chg) g_low_warned = 0;
        show_bat_status(pct, chg, false);
        return;
    }

    g_bat_last_pct = pct;
    if (chg) { g_low_warned = 0; return; }
    if (pct > 18) { g_low_warned = 0; return; }

    if (pct <= 5 && g_low_warned != 5) {
        g_low_warned = 5;
        show_bat_status(pct, false, true);
    } else if (pct <= 15 && g_low_warned == 0) {
        g_low_warned = 15;
        show_bat_status(pct, false, true);
    }
}

static void bat_watch() {
    bat_check(false);
    if (GDBusConnection* sys = g_bus_get_sync(G_BUS_TYPE_SYSTEM, nullptr, nullptr)) {
        auto on_props = [](GDBusConnection*, const gchar*, const gchar*, const gchar*, const gchar*, GVariant*, gpointer) {
            bat_check(true);
        };
        g_dbus_connection_signal_subscribe(sys, "org.freedesktop.UPower", "org.freedesktop.DBus.Properties",
            "PropertiesChanged", "/org/freedesktop/UPower", nullptr, G_DBUS_SIGNAL_FLAGS_NONE,
            on_props, nullptr, nullptr);
        g_dbus_connection_signal_subscribe(sys, "org.freedesktop.UPower", "org.freedesktop.DBus.Properties",
            "PropertiesChanged", "/org/freedesktop/UPower/devices/DisplayDevice", nullptr, G_DBUS_SIGNAL_FLAGS_NONE,
            on_props, nullptr, nullptr);
    }
    // Запасний перевірник раз на 15с (>= 5с, без швидкого polling)
    g_timeout_add_seconds(15, [](gpointer) -> gboolean {
        bat_check(true);
        return G_SOURCE_CONTINUE;
    }, nullptr);
}

// ================= СОКЕТ =================
static gboolean on_sock(GIOChannel* src, GIOCondition, gpointer) {
    int cfd = accept(g_io_channel_unix_get_fd(src), nullptr, nullptr);
    if (cfd < 0) return G_SOURCE_CONTINUE;
    struct timeval tv { 0, 200000 };
    setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    char buf[128] = {0};
    ssize_t n = read(cfd, buf, sizeof buf - 1);
    close(cfd);
    if (n <= 0) return G_SOURCE_CONTINUE;

    std::string cmd(buf);
    while (!cmd.empty() && (cmd.back() == '\n' || cmd.back() == '\r' || cmd.back() == ' ')) cmd.pop_back();

    if (cmd == "mic") {
        show_mic(-1);
    } else if (cmd.rfind("mic ", 0) == 0) {
        show_mic(atoi(cmd.c_str() + 4) ? 1 : 0);
    } else if (cmd == "caps") {
        // Невелика пауза 45мс, щоб Hyprland встиг оновити стан capsLock
        g_timeout_add(45, [](gpointer) -> gboolean { show_caps(-1); return G_SOURCE_REMOVE; }, nullptr);
    } else if (cmd.rfind("caps ", 0) == 0) {
        show_caps(atoi(cmd.c_str() + 5) ? 1 : 0);
    } else if (cmd == "shot") {
        show_shot();
    } else if (cmd == "bat") {
        int pct = 100; bool chg = false;
        read_bat_sysfs(pct, chg);
        show_bat_status(pct, chg, !chg && pct <= 15);
    } else if (cmd.rfind("bat ", 0) == 0) {
        int pct = 50, chg = 0;
        sscanf(cmd.c_str() + 4, "%d %d", &pct, &chg);
        pct = std::clamp(pct, 0, 100);
        show_bat_status(pct, chg != 0, chg == 0 && pct <= 15);
    }
    return G_SOURCE_CONTINUE;
}

static void setup_socket() {
    std::string path = sysui::home() + "/.config/SYSui/island.sock";
    unlink(path.c_str());
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return;
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    strncpy(a.sun_path, path.c_str(), sizeof a.sun_path - 1);
    if (bind(fd, (sockaddr*)&a, sizeof a) < 0 || listen(fd, 8) < 0) {
        close(fd);
        return;
    }
    g_io_add_watch(g_io_channel_unix_new(fd), G_IO_IN, on_sock, nullptr);
}

// ================= ACTIVATE =================
static void activate(GtkApplication*, gpointer) {
    // тільки спостерігач батареї (UPower, без polling швидше 15 с); картинку малює mgos-kosd
    bat_watch();
}
