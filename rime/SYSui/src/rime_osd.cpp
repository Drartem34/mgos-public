#include <gtk/gtk.h>
#include <gtk4-layer-shell.h>
#include "sysui_common.h"
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <dirent.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace {

constexpr int OSD_W = 300;
constexpr int OSD_FILLET = 14;
constexpr int OSD_WIN_W = OSD_W + 2 * OSD_FILLET;
constexpr int OSD_H = 40;
constexpr double IN_MS = 360.0;
constexpr double OUT_MS = 260.0;
constexpr guint HOLD_MS = 1800;

enum class Kind { VOL, BRI, NOTIFY };

GtkWidget* g_win = nullptr;
GtkWidget* g_area = nullptr;
GtkWidget* g_box = nullptr;
GtkWidget* g_fix = nullptr;   // GtkFixed: зсув вмісту без від'ємних margin (GTK warnings/підскок)
GtkWidget* g_icon = nullptr;
GtkWidget* g_bar = nullptr;
GtkWidget* g_lbl = nullptr;

Kind g_kind = Kind::VOL;
double g_vis = 0.0, g_from = 0.0;
bool g_open = false;
gint64 g_t0 = 0;
guint g_tick = 0, g_hide_id = 0;

std::string exec_cmd(const char* cmd) {
    FILE* p = popen(cmd, "r");
    if (!p) return "";
    char buf[256];
    std::string out;
    while (fgets(buf, sizeof(buf), p)) out += buf;
    pclose(p);
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
    return out;
}

void read_volume(double& frac, bool& muted, std::string& text) {
    std::string out = exec_cmd("wpctl get-volume @DEFAULT_AUDIO_SINK@ 2>/dev/null");
    muted = out.find("[MUTED]") != std::string::npos;
    double v = 0.0;
    size_t pos = out.find("Volume: ");
    if (pos != std::string::npos) {
        std::string s = out.substr(pos + 8);
        std::replace(s.begin(), s.end(), ',', '.');
        v = g_ascii_strtod(s.c_str(), nullptr);
    }
    int pct = (int)std::lround(v * 100.0);
    frac = std::clamp(v, 0.0, 1.0);
    text = muted ? "Muted" : (std::to_string(pct) + "%");
}

void read_brightness(double& frac, std::string& text) {
    frac = 0.5;
    text = "50%";
    DIR* d = opendir("/sys/class/backlight");
    if (!d) return;
    struct dirent* e;
    while ((e = readdir(d)) != nullptr) {
        if (e->d_name[0] == '.') continue;
        std::string base = std::string("/sys/class/backlight/") + e->d_name;
        std::ifstream fb(base + "/brightness"), fm(base + "/max_brightness");
        double cur = 0, mx = 0;
        if ((fb >> cur) && (fm >> mx) && mx > 0) {
            frac = std::clamp(cur / mx, 0.0, 1.0);
            text = std::to_string((int)std::lround(frac * 100.0)) + "%";
            break;
        }
    }
    closedir(d);
}

void apply_vis() {
    if (g_box) {
        if (g_fix) gtk_fixed_move(GTK_FIXED(g_fix), g_box, OSD_FILLET + 14, -std::round(OSD_H * (1.0 - g_vis)));
        gtk_widget_set_opacity(g_box, std::clamp((g_vis - 0.35) / 0.65, 0.0, 1.0));
    }
    if (g_area) gtk_widget_queue_draw(g_area);
}

void start_anim(bool open) {
    g_open = open;
    g_from = g_vis;
    g_t0 = g_get_monotonic_time();
    if (open && g_win && !gtk_widget_get_visible(g_win)) {
        gtk_widget_set_visible(g_win, TRUE);
    }
    if (!g_tick && g_win) {
        g_tick = gtk_widget_add_tick_callback(g_win, [](GtkWidget*, GdkFrameClock*, gpointer) -> gboolean {
            double dt = (g_get_monotonic_time() - g_t0) / 1000.0;
            double dur = g_open ? IN_MS : OUT_MS;
            double t = std::clamp(dt / dur, 0.0, 1.0);
            double e = g_open ? sysui::rime_spring(t) : sysui::rime_ease_io(t);
            g_vis = g_open ? (g_from + (1.0 - g_from) * e) : (g_from * (1.0 - e));
            apply_vis();
            if (t >= 1.0) {
                g_vis = g_open ? 1.0 : 0.0;
                apply_vis();
                if (!g_open && g_win) { gtk_widget_set_visible(g_win, FALSE); malloc_trim(0); }
                g_tick = 0;
                return G_SOURCE_REMOVE;
            }
            return G_SOURCE_CONTINUE;
        }, nullptr, nullptr);
    }
}

void schedule_hide() {
    if (g_hide_id) g_source_remove(g_hide_id);
    g_hide_id = g_timeout_add(HOLD_MS, [](gpointer) -> gboolean {
        g_hide_id = 0;
        start_anim(false);
        return G_SOURCE_REMOVE;
    }, nullptr);
}

void show_osd(Kind k, const std::string& msg = "") {
    g_kind = k;
    if (k == Kind::VOL) {
        double frac = 0; bool muted = false; std::string txt;
        read_volume(frac, muted, txt);
        gtk_label_set_text(GTK_LABEL(g_icon), muted ? "\U000F075F" : "\U000F057E");
        gtk_widget_set_visible(g_bar, TRUE);
        sysui::animate_fraction(g_bar, muted ? 0.0 : frac, 110);
        gtk_label_set_text(GTK_LABEL(g_lbl), txt.c_str());
    } else if (k == Kind::BRI) {
        double frac = 0; std::string txt;
        read_brightness(frac, txt);
        gtk_label_set_text(GTK_LABEL(g_icon), "\U000F00E0");
        gtk_widget_set_visible(g_bar, TRUE);
        sysui::animate_fraction(g_bar, frac, 110);
        gtk_label_set_text(GTK_LABEL(g_lbl), txt.c_str());
    } else {
        gtk_label_set_text(GTK_LABEL(g_icon), "\U000F009A");
        gtk_widget_set_visible(g_bar, FALSE);
        gtk_label_set_text(GTK_LABEL(g_lbl), msg.empty() ? "Notification" : msg.c_str());
    }
    start_anim(true);
    schedule_hide();
}

void draw_plate(GtkDrawingArea*, cairo_t* cr, int w, int, gpointer) {
    if (g_vis <= 0.001) return;
    double bw = 80.0 + (OSD_W - 80.0) * std::min(1.0, g_vis);
    double bh = std::max(10.0, OSD_H * g_vis);
    double x = (w - bw) * 0.5;
    double fr = OSD_FILLET * std::min(1.0, g_vis * 1.4);
    sysui::rime_draw_edge_plate(cr, x, 0.0, bw, bh, 14.0, fr, true);
}

void handle_cmd(const std::string& raw) {
    std::string s = raw;
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
    if (s.rfind("bri", 0) == 0) show_osd(Kind::BRI);
    else if (s.rfind("notify", 0) == 0) {
        std::string body = s.size() > 7 ? s.substr(7) : "";
        std::replace(body.begin(), body.end(), '|', ' ');
        show_osd(Kind::NOTIFY, body);
    } else if (s == "hide") {
        if (g_hide_id) { g_source_remove(g_hide_id); g_hide_id = 0; }
        start_anim(false);
    } else {
        show_osd(Kind::VOL);
    }
}

void bind_sock(const std::string& path) {
    unlink(path.c_str());
    int sfd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (sfd < 0) return;
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    strncpy(sa.sun_path, path.c_str(), sizeof(sa.sun_path) - 1);
    if (bind(sfd, (struct sockaddr*)&sa, sizeof(sa)) == 0 && listen(sfd, 8) == 0) {
        GIOChannel* ch = g_io_channel_unix_new(sfd);
        g_io_add_watch(ch, G_IO_IN, [](GIOChannel* src, GIOCondition, gpointer) -> gboolean {
            int fd = accept(g_io_channel_unix_get_fd(src), nullptr, nullptr);
            if (fd < 0) return G_SOURCE_CONTINUE;
            char buf[512] = {0};
            ssize_t n = read(fd, buf, sizeof(buf) - 1);
            close(fd);
            if (n > 0) handle_cmd(std::string(buf, n));
            return G_SOURCE_CONTINUE;
        }, nullptr);
    } else {
        close(sfd);
    }
}

std::string g_initial_cmd;

void activate(GtkApplication* app, gpointer) {
    static bool done = false;          // повторний activate (друга копія) не створює ще одне вікно
    if (done) return;
    done = true;
    sysui::mem_ready();

    GtkCssProvider* css = gtk_css_provider_new();
    gtk_css_provider_load_from_string(css, R"(
        window { background-color: transparent; }
        .rime-osd-icon { color: #ffffff; font-size: 16px; min-width: 20px; }
        .rime-osd-lbl { color: #e5e5e7; font-size: 13px; font-weight: 600; }
        progressbar.rime-osd-bar > trough { min-height: 4px; border-radius: 2px; background-color: #2c2c2e; background-image: none; }
        progressbar.rime-osd-bar > trough > progress { min-height: 4px; border-radius: 2px; background-color: #ffffff; background-image: none; }
    )");
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_USER + 1);

    g_win = gtk_application_window_new(app);
    gtk_widget_set_size_request(g_win, OSD_WIN_W, OSD_H);
    gtk_window_set_resizable(GTK_WINDOW(g_win), FALSE);
    gtk_layer_init_for_window(GTK_WINDOW(g_win));
    gtk_layer_set_namespace(GTK_WINDOW(g_win), "rime-osd");
    gtk_layer_set_layer(GTK_WINDOW(g_win), GTK_LAYER_SHELL_LAYER_OVERLAY);
    gtk_layer_set_anchor(GTK_WINDOW(g_win), GTK_LAYER_SHELL_EDGE_TOP, TRUE);
    gtk_layer_set_exclusive_zone(GTK_WINDOW(g_win), -1);

    GtkWidget* ov = gtk_overlay_new();
    gtk_widget_set_size_request(ov, OSD_WIN_W, OSD_H);
    gtk_widget_set_overflow(ov, GTK_OVERFLOW_HIDDEN);

    g_area = gtk_drawing_area_new();
    gtk_widget_set_size_request(g_area, OSD_WIN_W, OSD_H);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(g_area), draw_plate, nullptr, nullptr);
    gtk_widget_set_can_target(g_area, FALSE);

    g_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_size_request(g_box, OSD_W - 28, OSD_H);
    gtk_widget_set_halign(g_box, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(g_box, GTK_ALIGN_START);

    g_icon = gtk_label_new("\U000F057E");
    gtk_widget_add_css_class(g_icon, "rime-osd-icon");

    g_bar = gtk_progress_bar_new();
    gtk_widget_add_css_class(g_bar, "rime-osd-bar");
    gtk_widget_set_valign(g_bar, GTK_ALIGN_CENTER);
    gtk_widget_set_hexpand(g_bar, TRUE);

    g_lbl = gtk_label_new("100%");
    gtk_widget_add_css_class(g_lbl, "rime-osd-lbl");
    gtk_label_set_ellipsize(GTK_LABEL(g_lbl), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(g_lbl), 24);

    gtk_box_append(GTK_BOX(g_box), g_icon);
    gtk_box_append(GTK_BOX(g_box), g_bar);
    gtk_box_append(GTK_BOX(g_box), g_lbl);

    gtk_overlay_set_child(GTK_OVERLAY(ov), g_area);
    g_fix = gtk_fixed_new();
    gtk_widget_set_can_target(g_fix, FALSE);
    gtk_fixed_put(GTK_FIXED(g_fix), g_box, OSD_FILLET + 14, -OSD_H);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), g_fix);
    gtk_window_set_child(GTK_WINDOW(g_win), ov);

    g_signal_connect(g_win, "map", G_CALLBACK(+[](GtkWidget* w, gpointer) {
        if (GdkSurface* s = gtk_native_get_surface(GTK_NATIVE(w))) {
            cairo_region_t* empty = cairo_region_create();
            gdk_surface_set_input_region(s, empty);
            cairo_region_destroy(empty);
        }
    }), nullptr);

    std::string sd = sysui::state_dir();
    bind_sock(sd + "/osd.sock");
    bind_sock(sd + "/volume.sock");
    bind_sock(sd + "/brightness.sock");
    bind_sock(sd + "/notify.sock");

    gtk_widget_set_visible(g_win, FALSE);
    if (!g_initial_cmd.empty()) handle_cmd(g_initial_cmd);
}

} // namespace

int main(int argc, char** argv) {
    sysui::rime_guard_or_exit("rime-osd");
    for (int i = 1; i < argc; i++) {
        if (!g_initial_cmd.empty()) g_initial_cmd += " ";
        g_initial_cmd += argv[i];
    }
    // Клієнтський режим: якщо демон уже слухає — передаємо команду й виходимо
    // (без fork bash/socat; демон стартує on-demand при першому натисканні).
    if (!g_initial_cmd.empty()) {
        std::string path = sysui::state_dir() + "/osd.sock";
        int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd >= 0) {
            struct sockaddr_un sa;
            memset(&sa, 0, sizeof(sa));
            sa.sun_family = AF_UNIX;
            strncpy(sa.sun_path, path.c_str(), sizeof(sa.sun_path) - 1);
            if (connect(fd, (struct sockaddr*)&sa, sizeof(sa)) == 0) {
                ssize_t w = write(fd, g_initial_cmd.c_str(), g_initial_cmd.size());
                close(fd);
                return w > 0 ? 0 : 1;
            }
            close(fd);
        }
    }
    sysui::mem_init();
    GtkApplication* app = gtk_application_new("com.rime.osd", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), nullptr);
    g_application_hold(G_APPLICATION(app));
    int st = g_application_run(G_APPLICATION(app), 1, argv);
    g_object_unref(app);
    return st;
}
