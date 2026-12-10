#include <gtk/gtk.h>
#include <gtk4-layer-shell.h>
#include "sysui_common.h"
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <iostream>
#include <string>
#include <fstream>
#include <algorithm>
#include <cstring> // Для очищення пам'яті (memset)
#include <vector>
#include <cstdio>
#include <gio/gio.h>
#include <sys/time.h>

GtkWidget* osd_window = nullptr;
GtkWidget* title_label = nullptr;
GtkWidget* artist_label = nullptr;
GtkWidget* art_box = nullptr;

guint hide_timer_id = 0;
std::string current_art_url = "";
GtkCssProvider* art_css_provider = nullptr;

// ================= ЛОГІКА ПЛЕЄРА =================
// Запускає програму НАПРЯМУ, без shell: аргументи (назва плеєра, URL обкладинки) ніяк не інтерпретуються,
// тож метадані треку не можуть «вистрілити» командою. Повертає stdout без кінцевих \n.
static std::string run(const std::vector<std::string>& args) {
    std::vector<char*> argv;
    for (auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    gchar* out = nullptr;
    if (!g_spawn_sync(nullptr, argv.data(), nullptr,
                      (GSpawnFlags)(G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL),
                      nullptr, nullptr, &out, nullptr, nullptr, nullptr)) return "";
    std::string res = out ? out : "";
    g_free(out);
    while (!res.empty() && res.back() == '\n') res.pop_back();
    return res;
}

static void set_art_css(const std::string& file_path) {
    std::string css;
    if (file_path.empty()) {
        css = ".art-box { background-image: none; }";
    } else {
        GFile* f = g_file_new_for_path(file_path.c_str());
        char* uri = g_file_get_uri(f);
        g_object_unref(f);
        std::string u = uri ? uri : "";
        g_free(uri);
        // URI може містити ' — у CSS-рядку його треба екранувати
        std::string esc;
        for (char c : u) { if (c == '\'') esc += "%27"; else if (c == '\\') esc += "%5C"; else esc += c; }
        css = ".art-box { background-image: url('" + esc + "'); background-size: cover; background-position: center; }";
    }
    gtk_css_provider_load_from_string(art_css_provider, css.c_str());
}

// кеш обкладинок: ~/.cache/SYSui/art (0700), а не спільний /tmp з передбачуваними іменами
static std::string art_cache_dir() {
    static std::string dir = [] {
        std::string d = std::string(g_get_user_cache_dir()) + "/SYSui/art";
        g_mkdir_with_parents(d.c_str(), 0700);
        return d;
    }();
    return dir;
}

struct ArtJob { std::string key, tmp, path; };

static void on_art_downloaded(GObject* src, GAsyncResult* res, gpointer data) {
    ArtJob* job = static_cast<ArtJob*>(data);
    GError* err = nullptr;
    gboolean ok = g_subprocess_wait_check_finish(G_SUBPROCESS(src), res, &err);
    if (err) g_error_free(err);
    if (ok && rename(job->tmp.c_str(), job->path.c_str()) == 0) {
        if (job->key == current_art_url) set_art_css(job->path);   // трек не встиг змінитися
    } else {
        unlink(job->tmp.c_str());
    }
    g_object_unref(src);
    delete job;
}

// Завантаження обкладинки у фоні: головний цикл GTK більше не зависає, поки curl тягне картинку
static void fetch_art_async(const std::string& key, const std::string& url, const std::string& path) {
    static unsigned seq = 0;   // унікальний тимчасовий файл: два завантаження однієї обкладинки не пишуть в один файл
    ArtJob* job = new ArtJob{key, path + "." + std::to_string(getpid()) + "." + std::to_string(++seq) + ".part", path};
    GError* err = nullptr;
    GSubprocess* p = g_subprocess_new((GSubprocessFlags)(G_SUBPROCESS_FLAGS_STDOUT_SILENCE | G_SUBPROCESS_FLAGS_STDERR_SILENCE), &err,
                                      "curl", "-fsSL", "--proto", "=https,http", "--max-time", "8",
                                      "--max-filesize", "5000000", "-o", job->tmp.c_str(), "--", url.c_str(), nullptr);
    if (!p) { if (err) g_error_free(err); delete job; return; }
    g_subprocess_wait_check_async(p, nullptr, on_art_downloaded, job);
}

void update_music_ui() {
    if (!art_css_provider) {
        art_css_provider = gtk_css_provider_new();
        gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(art_css_provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    }

    // Один виклик замість пайплайна grep|head|cut. Пріоритет: Spotify, якщо грає; інакше перший плеєр, що грає.
    // (Старий варіант брав перше слово з `playerctl -a status`, тобто «Playing», а не назву плеєра.)
    std::string player = "spotify";
    {
        std::string list = run({"playerctl", "-a", "status", "--format", "{{playerName}}\t{{status}}"});
        std::string first_playing;
        size_t pos = 0;
        while (pos <= list.size()) {
            size_t eol = list.find('\n', pos);
            std::string line = list.substr(pos, eol == std::string::npos ? std::string::npos : eol - pos);
            size_t tab = line.find('\t');
            if (tab != std::string::npos && line.compare(tab + 1, std::string::npos, "Playing") == 0) {
                std::string name = line.substr(0, tab);
                if (name == "spotify") { first_playing = name; break; }
                if (first_playing.empty()) first_playing = name;
            }
            if (eol == std::string::npos) break;
            pos = eol + 1;
        }
        if (!first_playing.empty()) player = first_playing;
    }

    // Назва, виконавець і обкладинка одним викликом (було три). Розбираємо з кінця: обкладинка — останній рядок,
    // виконавець — передостанній, решта — назва (на випадок \n у назві).
    std::string meta = run({"playerctl", "-p", player, "metadata", "--format", "{{title}}\n{{artist}}\n{{mpris:artUrl}}"});
    std::string title, artist, art_url;
    {
        size_t l2 = meta.rfind('\n');
        if (l2 != std::string::npos) {
            art_url = meta.substr(l2 + 1);
            size_t l1 = l2 > 0 ? meta.rfind('\n', l2 - 1) : std::string::npos;
            if (l1 != std::string::npos) { title = meta.substr(0, l1); artist = meta.substr(l1 + 1, l2 - l1 - 1); }
            else title = meta.substr(0, l2);
        } else title = meta;
    }

    gtk_label_set_text(GTK_LABEL(title_label), title.empty() ? "..." : title.c_str());
    gtk_label_set_text(GTK_LABEL(artist_label), artist.empty() ? "..." : artist.c_str());

    if (!art_url.empty() && art_url != current_art_url) {
        current_art_url = art_url;

        if (art_url.rfind("file://", 0) == 0) {
            char* fn = g_filename_from_uri(art_url.c_str(), nullptr, nullptr);   // розкодовує %20 тощо
            set_art_css(fn && g_file_test(fn, G_FILE_TEST_IS_REGULAR) ? fn : "");
            g_free(fn);
            return;
        }
        if (art_url.rfind("https://", 0) != 0 && art_url.rfind("http://", 0) != 0) { set_art_css(""); return; }

        std::string url = art_url;
        if (url.find("googleusercontent.com") != std::string::npos || url.find("spotify") != std::string::npos) {
            url = "https://i.scdn.co/image/" + url.substr(url.find_last_of('/') + 1);
        }

        std::string path = art_cache_dir() + "/" + std::to_string(std::hash<std::string>{}(url)) + ".img";
        if (g_file_test(path.c_str(), G_FILE_TEST_IS_REGULAR)) {
            set_art_css(path);
        } else {
            set_art_css("");                          // поки качається — порожня рамка, а не обкладинка попереднього треку
            fetch_art_async(art_url, url, path);
        }
    }
}

// ================= CSS =================
void apply_css() {
    static GtkCssProvider* provider = nullptr;
    bool first = !provider;
    if (first) provider = gtk_css_provider_new();
    std::string css = R"(
        window { background: transparent; }
        * { font-family: "JetBrainsMono Nerd Font", "SF Pro Display", sans-serif; outline: none; }

        .mus-box {
            background-color: rgba(20, 20, 20, 0.5); 
            border: 1px solid rgba(255, 255, 255, 0.2);
            border-radius: 17px;
            padding: 5px 10px 5px 5px;
        }

        .art-box {
            border-radius: 7px;
            margin-right: 10px;
            min-width: 46px;
            min-height: 46px;
            max-width: 46px;
            max-height: 46px;
            background-color: rgba(0,0,0,0.3);
        }

        .title-label { color: #ffffff; font-size: 12px; font-weight: 900; }
        .artist-label { color: rgba(255,255,255,0.75); font-size: 9px; font-weight: 600; }
    )";
    gtk_css_provider_load_from_string(provider, sysui::lightify_css(css).c_str());
    if (first) {
        gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
        sysui::watch_light_theme(apply_css);
    }
}

// ================= ОБРОБКА СОКЕТА =================
gboolean hide_osd(gpointer data) {
    gtk_widget_set_visible(osd_window, FALSE);
    hide_timer_id = 0;
    return G_SOURCE_REMOVE;
}

gboolean on_socket_message(GIOChannel *source, GIOCondition condition, gpointer data) {
    int server_fd = g_io_channel_unix_get_fd(source);
    int client_fd = accept(server_fd, NULL, NULL);
    
    if (client_fd >= 0) {
        struct timeval tv { 0, 200000 };   // клієнт, що підключився й мовчить, не повісить головний цикл GTK
        setsockopt(client_fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        char buffer[256] = {0};
        int bytes_read = read(client_fd, buffer, sizeof(buffer)-1);
        
        if (bytes_read > 0) {
            std::string command(buffer);
            
            if (command.find("show") != std::string::npos) {
                update_music_ui();
                gtk_widget_set_visible(osd_window, TRUE);
                gtk_window_present(GTK_WINDOW(osd_window)); 
                
                if (hide_timer_id > 0) g_source_remove(hide_timer_id);
                hide_timer_id = g_timeout_add(3000, hide_osd, nullptr);
            }
        }
        close(client_fd);
    }
    return G_SOURCE_CONTINUE;
}

void setup_ipc_socket(const char* socket_path) {
    unlink(socket_path); 
    
    int server_fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);   // CLOEXEC: сокет не тече в дочірні процеси (curl, playerctl)
    if (server_fd < 0) return;

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr)); // Очищення пам'яті
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, socket_path, sizeof(addr.sun_path)-1);
    
    if (bind(server_fd, (struct sockaddr*)&addr, sizeof(addr)) < 0 || listen(server_fd, 5) < 0) {
        close(server_fd);   // раніше дескриптор тут витікав
        return;
    }

    GIOChannel* channel = g_io_channel_unix_new(server_fd);
    g_io_add_watch(channel, G_IO_IN, on_socket_message, NULL);
}

// ================= ACTIVATE & MAIN =================
static void activate(GtkApplication* app, gpointer) {
    sysui::mem_ready();
    // Вмикаємо сокет
    setup_ipc_socket((sysui::home() + "/.config/SYSui/music.sock").c_str());
    
    apply_css();

    osd_window = gtk_application_window_new(app);
    sysui::release_on_hide(osd_window);
    sysui::pop_on_show(osd_window, nullptr);
    sysui::live_css(".mus-box { border-color: @ACCENT_A30@; }");
    gtk_layer_init_for_window(GTK_WINDOW(osd_window));
    gtk_layer_set_namespace(GTK_WINDOW(osd_window), "megumin_osd");
    gtk_layer_set_layer(GTK_WINDOW(osd_window), GTK_LAYER_SHELL_LAYER_OVERLAY);

    gtk_layer_set_anchor(GTK_WINDOW(osd_window), GTK_LAYER_SHELL_EDGE_BOTTOM, TRUE);
    gtk_layer_set_margin(GTK_WINDOW(osd_window), GTK_LAYER_SHELL_EDGE_BOTTOM, 120);
    sysui::follow_osd_position(osd_window, false);   // «Налаштування → OSD»

    GtkWidget* osd_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(osd_box, "mus-box");
    gtk_widget_set_size_request(osd_box, sysui::OSD_WIDTH, sysui::OSD_HEIGHT);
    gtk_widget_set_halign(osd_box, GTK_ALIGN_CENTER);

    art_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(art_box, "art-box");
    gtk_box_append(GTK_BOX(osd_box), art_box);

    GtkWidget* center_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_valign(center_box, GTK_ALIGN_CENTER);
    gtk_widget_set_hexpand(center_box, TRUE); 

    title_label = gtk_label_new("...");
    gtk_widget_add_css_class(title_label, "title-label");
    gtk_widget_set_halign(title_label, GTK_ALIGN_START);
    gtk_label_set_ellipsize(GTK_LABEL(title_label), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(title_label), 18);

    artist_label = gtk_label_new("");
    gtk_widget_add_css_class(artist_label, "artist-label");
    gtk_widget_set_halign(artist_label, GTK_ALIGN_START);
    gtk_label_set_ellipsize(GTK_LABEL(artist_label), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(artist_label), 22);

    gtk_box_append(GTK_BOX(center_box), title_label);
    gtk_box_append(GTK_BOX(center_box), artist_label);

    gtk_box_append(GTK_BOX(osd_box), center_box);

    gtk_window_set_child(GTK_WINDOW(osd_window), sysui::bb::underlay(osd_window, osd_box, "megumin_osd", 17, nullptr, true, true));   // запечений блюр
    gtk_widget_set_visible(osd_window, FALSE); 
}

int main(int argc, char** argv) {
    sysui::mem_init();
    GtkApplication* app = gtk_application_new("com.megumin.osd", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), nullptr);
    g_application_hold(G_APPLICATION(app)); 
    return g_application_run(G_APPLICATION(app), argc, argv);
}