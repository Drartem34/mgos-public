// shot_hook.h — прихований автознімок вікон SYSui для tests/ui_shots.sh.
// Активний ЛИШЕ коли задано env MGOS_SHOT=<out.png>; інакше нічого не робить.
// Працює під GDK_BACKEND=broadway (нічого не з'являється на екрані): через ~2.5 с показує всі
// toplevel-вікна, ще через 1 с рендерить кожне (size_allocate + class->snapshot + render_texture,
// див. пам'ять gtk-hidden-screenshots), пише PNG і виходить. Код виходу: 0 — є вміст,
// 4 — знімок порожній (одноколірний), 3 — вікон немає.
// Найбільше вікно → <out.png>, решта → <out>_2.png, _3.png ...
#pragma once
#include <gtk/gtk.h>
#include <cstdlib>
#include <unistd.h>
#include <string>
#include <vector>

namespace sysui {
namespace shot {

inline bool uniform(GdkTexture* t) {
    int w = gdk_texture_get_width(t), h = gdk_texture_get_height(t);
    if (w < 1 || h < 1) return true;
    std::vector<guchar> d((size_t)w * h * 4);
    gdk_texture_download(t, d.data(), w * 4);
    for (size_t i = 4; i + 3 < d.size(); i += 4)
        if (d[i] != d[0] || d[i + 1] != d[1] || d[i + 2] != d[2] || d[i + 3] != d[3]) return false;
    return d[3] != 0 ? false : true;   // повністю одноколірний: порожнім вважаємо лише прозорий; суцільний фон — теж підозрілий
}

inline gboolean phase2(gpointer) {
    std::string out = getenv("MGOS_SHOT");
    GListModel* m = gtk_window_get_toplevels();
    struct Item { GtkWindow* w; int W, H; };
    std::vector<Item> items;
    for (guint i = 0, n = g_list_model_get_n_items(m); i < n; i++) {
        GtkWindow* w = GTK_WINDOW(g_list_model_get_item(m, i));
        int mn, nat, W = 0, H = 0;
        gtk_widget_measure(GTK_WIDGET(w), GTK_ORIENTATION_HORIZONTAL, -1, &mn, &nat, nullptr, nullptr); W = nat;
        gtk_widget_measure(GTK_WIDGET(w), GTK_ORIENTATION_VERTICAL, W, &mn, &nat, nullptr, nullptr); H = nat;
        int dw, dh; gtk_window_get_default_size(w, &dw, &dh);
        if (dw > W) W = dw;
        if (dh > H) H = dh;
        if (W < 1 || H < 1) continue;
        items.push_back({w, W, H});
    }
    if (items.empty()) _exit(3);
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return (long)a.W * a.H > (long)b.W * b.H; });
    int rc = 4, idx = 0;
    for (auto& it : items) {
        GtkWidget* win = GTK_WIDGET(it.w);
        GtkWidget* child = gtk_window_get_child(it.w);
        if (child) gtk_widget_allocate(child, it.W, it.H, -1, nullptr);
        GtkSnapshot* snap = gtk_snapshot_new();
        GTK_WIDGET_GET_CLASS(win)->snapshot(win, snap);
        GskRenderNode* node = gtk_snapshot_free_to_node(snap);
        GskRenderer* r = gtk_native_get_renderer(GTK_NATIVE(it.w));
        if (!node || !r) continue;
        graphene_rect_t b = GRAPHENE_RECT_INIT(0, 0, it.W, it.H);
        GdkTexture* tex = gsk_renderer_render_texture(r, node, &b);
        if (tex) {
            std::string p = out;
            if (idx > 0) {
                size_t dot = p.rfind(".png");
                p = (dot == std::string::npos ? p : p.substr(0, dot)) + "_" + std::to_string(idx + 1) + ".png";
            }
            gdk_texture_save_to_png(tex, p.c_str());
            if (idx == 0 && !uniform(tex)) rc = 0;
            g_object_unref(tex);
        }
        gsk_render_node_unref(node);
        idx++;
    }
    _exit(rc);   // не exit(): атексит із фоновими потоками (topbar) може зависнути
    return G_SOURCE_REMOVE;
}

inline gboolean phase1(gpointer) {
    GListModel* m = gtk_window_get_toplevels();
    for (guint i = 0, n = g_list_model_get_n_items(m); i < n; i++) {
        GtkWindow* w = GTK_WINDOW(g_list_model_get_item(m, i));
        gtk_widget_set_visible(GTK_WIDGET(w), TRUE);
    }
    g_timeout_add(1000, phase2, nullptr);
    return G_SOURCE_REMOVE;
}

struct Init {
    Init() {
        const char* o = getenv("MGOS_SHOT");
        if (o && *o) g_timeout_add(2500, phase1, nullptr);
    }
};
inline Init g_init;

}  // namespace shot
}  // namespace sysui
