// ===================== Панель дій програми (ПКМ / довге утримання по іконці) =====================
// НЕ окреме вікно: GtkRevealer g_ap_rev живе всередині тієї ж плашки доку (.dock-wrapper) НАД рядом іконок.
// Розкриття → плашка доку росте вгору одним блоком (layer доку прив'язаний до низу), іконки на місці.
// Клік повз / Esc: на час відкриття — прозора «пастка» mgos_apcatch (layer на весь екран, вхід лише
// поза доком, клавіатура exclusive), знищується при закритті. Таймери живуть лише поки панель відкрита.
static GtkWidget *g_ap_rev = nullptr, *g_ap_btn = nullptr, *g_ap_panel = nullptr, *g_ap_catch = nullptr;
static GtkCssProvider* g_ap_css = nullptr;
static guint g_ap_vol_t = 0, g_ap_tick = 0, g_ap_close_t = 0; static int g_ap_vol_val = 0;

static void ap_sh(const std::string& c) { std::string s = c + " >/dev/null 2>&1 &"; if (system(s.c_str())) {} }
static std::string ap_trim(std::string s) { while (!s.empty() && (s.back() == '\n' || s.back() == ' ')) s.pop_back(); return s; }

static void ap_catch_destroy() {
    if (g_ap_catch) { gtk_window_destroy(GTK_WINDOW(g_ap_catch)); g_ap_catch = nullptr; }
}

static void ap_close() {
    if (!g_ap_is_open) return;
    g_ap_is_open = false; g_ap_btn = nullptr;
    if (g_ap_tick) { g_source_remove(g_ap_tick); g_ap_tick = 0; }
    ap_catch_destroy();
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

// кнопка: гліф + (необов'язково) підпис; підписи еліпсуються, щоб панель не розширювала плашку
static GtkWidget* ap_button(const std::string& glyph, const std::string& label, const char* cls, std::function<void(GtkWidget*)> fn) {
    GtkWidget* b = gtk_button_new();
    gtk_widget_add_css_class(b, "ap-btn");
    if (cls && *cls) gtk_widget_add_css_class(b, cls);
    GtkWidget* bx = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_halign(bx, GTK_ALIGN_CENTER);
    if (!glyph.empty()) { GtkWidget* g = gtk_label_new(glyph.c_str()); gtk_widget_add_css_class(g, "ap-glyph"); gtk_box_append(GTK_BOX(bx), g); }
    if (!label.empty()) {
        GtkWidget* l = gtk_label_new(label.c_str());
        gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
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
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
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
            if (g_ap_vol.frac) snprintf(v, sizeof v, "%.2f", g_ap_vol_val / 100.0); else snprintf(v, sizeof v, "%d", g_ap_vol_val);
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
        ".ap-name { color: " + fg + "; font-weight: 700; font-size: 13px; }\n"
        ".ap-status { color: " + fg2 + "; font-size: 11px; }\n"
        ".ap-btn { min-height: 34px; border-radius: 10px; padding: 0 8px; border: none; box-shadow: none; background: " + btn + "; color: " + fg + "; font-size: 12px; }\n"
        ".ap-btn:hover { background: " + btnh + "; }\n"
        ".ap-btn:active { background: " + btna + "; }\n"
        ".ap-btn.big { min-height: 40px; font-weight: 600; }\n"
        ".ap-btn.red { background: #e5484d; color: #fff; } .ap-btn.red:hover { background: #f0616a; }\n"
        ".ap-btn.green { background: #30a46c; color: #fff; } .ap-btn.green:hover { background: #3cb179; }\n"
        ".ap-btn.accent { background: " + acc + "; color: #fff; }\n"
        ".ap-btn.danger { background: rgba(229,72,77,0.16); color: " + std::string(light ? "#c62f35" : "#ff8a8e") + "; }\n"
        ".ap-btn.danger:hover { background: rgba(229,72,77,0.30); }\n"
        ".ap-btn.danger.armed { background: #e5484d; color: #fff; }\n"
        ".ap-mini { min-height: 34px; padding: 2px 2px; }\n"
        ".ap-mini-lbl { font-size: 9px; }\n"
        ".ap-glyph { font-size: 14px; }\n"
        ".ap-sep { min-height: 1px; background: " + sep + "; margin: 2px 6px; }\n"
        ".ap-lbl { color: " + fg2 + "; font-size: 11px; }\n"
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
    return p == std::string::npos ? 0.0 : atof(o.c_str() + p + 7) * 100.0;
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

// пастка кліків повз панель: прозорий layer на весь екран; вхід — скрізь, крім прямокутника доку
static void ap_catch_region() {
    if (!g_ap_catch || !g_window) return;
    GdkSurface* s = gtk_native_get_surface(GTK_NATIVE(g_ap_catch));
    if (!s) return;
    int mw = 1920, mh = 1080; get_monitor_size(mw, mh);
    int w = gtk_widget_get_width(g_window), h = gtk_widget_get_height(g_window);
    if (g_ap_panel) { int mn = 0, nat = 0; gtk_widget_measure(g_ap_panel, GTK_ORIENTATION_VERTICAL, w, &mn, &nat, nullptr, nullptr);
        if (!gtk_revealer_get_child_revealed(GTK_REVEALER(g_ap_rev))) h += nat; }
    cairo_rectangle_int_t all = {0, 0, mw, mh}, dock = {(mw - w) / 2, mh - h, w, h};
    cairo_region_t* r = cairo_region_create_rectangle(&all);
    cairo_region_subtract_rectangle(r, &dock);
    gdk_surface_set_input_region(s, r);
    cairo_region_destroy(r);
}
static void ap_catch_create() {
    if (g_ap_catch) { ap_catch_region(); return; }
    GtkWidget* win = gtk_window_new();
    gtk_layer_init_for_window(GTK_WINDOW(win));
    gtk_layer_set_namespace(GTK_WINDOW(win), "mgos_apcatch");   // не «dock*»: на dock висить blur-правило
    gtk_layer_set_layer(GTK_WINDOW(win), GTK_LAYER_SHELL_LAYER_TOP);
    for (auto e : { GTK_LAYER_SHELL_EDGE_TOP, GTK_LAYER_SHELL_EDGE_LEFT, GTK_LAYER_SHELL_EDGE_RIGHT, GTK_LAYER_SHELL_EDGE_BOTTOM })
        gtk_layer_set_anchor(GTK_WINDOW(win), e, TRUE);
    gtk_layer_set_exclusive_zone(GTK_WINDOW(win), -1);
    gtk_layer_set_keyboard_mode(GTK_WINDOW(win), GTK_LAYER_SHELL_KEYBOARD_MODE_EXCLUSIVE);   // Esc працює одразу
    GtkWidget* area = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_hexpand(area, TRUE); gtk_widget_set_vexpand(area, TRUE);
    gtk_window_set_child(GTK_WINDOW(win), area);
    GtkGesture* c = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(c), 0);
    g_signal_connect(c, "pressed", G_CALLBACK(+[](GtkGestureClick*, int, double, double, gpointer) { ap_close(); }), nullptr);
    gtk_widget_add_controller(area, GTK_EVENT_CONTROLLER(c));
    GtkEventController* key = gtk_event_controller_key_new();
    g_signal_connect(key, "key-pressed", G_CALLBACK(+[](GtkEventControllerKey*, guint k, guint, GdkModifierType, gpointer) -> gboolean {
        if (k == GDK_KEY_Escape) { ap_close(); return TRUE; } return FALSE; }), nullptr);
    gtk_widget_add_controller(win, key);
    g_signal_connect(win, "map", G_CALLBACK(+[](GtkWidget*, gpointer) { ap_catch_region(); }), nullptr);
    g_ap_catch = win;
    gtk_window_present(GTK_WINDOW(win));
    ap_catch_region();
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
    GtkGesture* inside = gtk_gesture_click_new();   // клік по панелі не проходить далі
    g_signal_connect(inside, "pressed", G_CALLBACK(+[](GtkGestureClick* g, int, double, double, gpointer) {
        gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED); }), nullptr);
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(inside), GTK_PHASE_BUBBLE);
    gtk_widget_add_controller(panel, GTK_EVENT_CONTROLLER(inside));

    // шапка: ім'я + стан
    GtkWidget* hd = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    GtkWidget* ln = gtk_label_new(name.c_str());
    gtk_widget_add_css_class(ln, "ap-name"); gtk_label_set_xalign(GTK_LABEL(ln), 0);
    gtk_label_set_ellipsize(GTK_LABEL(ln), PANGO_ELLIPSIZE_END);
    gtk_box_append(GTK_BOX(hd), ln);
    std::string status;
    if (discord) status = "● онлайн" + (title.empty() ? std::string() : " · " + title);
    else if (player) { std::string m = ap_trim(exec(pl + "metadata --format '{{artist}} — {{title}}' 2>/dev/null")); status = (m.empty() || m == "—" || m == " —") ? "нічого не грає" : m; }
    else status = nwin == 0 ? "не запущено" : nwin == 1 ? "1 вікно" : std::to_string(nwin) + (nwin < 5 ? " вікна" : " вікон");
    GtkWidget* ls = gtk_label_new(status.c_str());
    gtk_widget_add_css_class(ls, "ap-status"); gtk_label_set_xalign(GTK_LABEL(ls), 0);
    gtk_label_set_ellipsize(GTK_LABEL(ls), PANGO_ELLIPSIZE_END);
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
        gtk_widget_add_css_class(dl, "ap-lbl"); gtk_label_set_xalign(GTK_LABEL(dl), 0); gtk_label_set_ellipsize(GTK_LABEL(dl), PANGO_ELLIPSIZE_END);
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
        gtk_box_append(GTK_BOX(panel), ap_slider(atof(pv.c_str()) * 100.0, pl + "volume ", true, "", "\U000F057E"));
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

    // C. Усі програми: ряд «Вікно» і ряд «Процес»
    if (!addr.empty()) {
        GtkWidget* w1 = row(4);
        gtk_box_append(GTK_BOX(w1), ap_mini("\U000F05B0", "Згорн.", "Згорнути на док", "", [addr](GtkWidget*) { stash_window(addr); ap_close(); }));
        gtk_box_append(GTK_BOX(w1), ap_mini(fs ? "\U000F0294" : "\U000F0293", "Екран", "На весь екран", "", [addr](GtkWidget*) {
            ap_sh("hyprctl --batch 'dispatch focuswindow address:" + addr + " ; dispatch fullscreen 1'"); ap_close(); }));
        gtk_box_append(GTK_BOX(w1), ap_mini("\U000F05B3", "Float", "Плаваюче / плитка", "", [addr](GtkWidget*) {
            ap_sh("hyprctl dispatch togglefloating address:" + addr); }));
        GtkWidget* wsrow = row(4);
        gtk_widget_set_visible(wsrow, FALSE);
        gtk_box_append(GTK_BOX(w1), ap_mini("\U000F0570", "Стіл", "Перемістити на воркспейс…", "", [wsrow](GtkWidget*) {
            gtk_widget_set_visible(wsrow, !gtk_widget_get_visible(wsrow)); }));
        gtk_box_append(GTK_BOX(w1), ap_mini("\U000F0415", "Нове", "Нове вікно", "", [cls](GtkWidget*) {
            std::string e = find_exec_for_class(cls); if (!e.empty()) launch_app(e); ap_close(); }));
        for (int i = 1; i <= 5; i++) {
            std::string n = std::to_string(i);
            gtk_box_append(GTK_BOX(wsrow), ap_button("", n, "", [addr, n](GtkWidget*) {
                ap_sh("hyprctl dispatch movetoworkspacesilent " + n + ",address:" + addr); ap_close(); }));
        }
        gtk_box_append(GTK_BOX(panel), w1);
        gtk_box_append(GTK_BOX(panel), wsrow);

        GtkWidget* sp = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0); gtk_widget_add_css_class(sp, "ap-sep");
        gtk_box_append(GTK_BOX(panel), sp);
        GtkWidget* w2 = row(4);
        gtk_box_append(GTK_BOX(w2), ap_mini("\U000F05AD", "Закрити", "Закрити вікно (м'яко)", "danger", [addr](GtkWidget*) { close_window_graceful(addr); ap_close(); }));
        gtk_box_append(GTK_BOX(w2), ap_mini("\U000F0453", "Перезап.", "Перезапустити програму", "danger", [addr, cls, pid](GtkWidget*) {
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
        gtk_box_append(GTK_BOX(w2), ap_mini("\U000F0A7A", "Примус.", "Примусово завершити (kill -9; root → pkexec)", "danger", [addr, pid](GtkWidget* b) {
            if (!gtk_widget_has_css_class(b, "armed")) {   // перший клік — «Точно?», другий протягом 2 с — виконати
                gtk_widget_add_css_class(b, "armed"); ap_btn_label(b, "Точно?");
                g_object_ref(b);
                g_timeout_add(2000, +[](gpointer p) -> gboolean {
                    GtkWidget* bb = (GtkWidget*)p; gtk_widget_remove_css_class(bb, "armed"); ap_btn_label(bb, "Примус."); g_object_unref(bb);
                    return G_SOURCE_REMOVE; }, b);
                return;
            }
            ap_force_kill(pid, addr); ap_close(); }));
        gtk_box_append(GTK_BOX(panel), w2);
        GtkWidget* il = gtk_label_new(ap_proc_info(pid).c_str());
        gtk_widget_add_css_class(il, "ap-lbl"); gtk_label_set_xalign(GTK_LABEL(il), 0.5); gtk_label_set_ellipsize(GTK_LABEL(il), PANGO_ELLIPSIZE_END);
        gtk_box_append(GTK_BOX(panel), il);
    } else {
        GtkWidget* r = row(8);
        gtk_box_append(GTK_BOX(r), ap_button("\U000F040A", "Запустити", "accent", [cls](GtkWidget*) {
            std::string e = find_exec_for_class(cls); if (!e.empty()) launch_app(e); ap_close(); }));
        gtk_box_append(GTK_BOX(panel), r);
    }
    return panel;
}

static void ap_open(GtkWidget* btn, const std::string& force_cls = "") {
    if (!g_ap_rev) return;
    if (g_ap_is_open && g_ap_btn == btn) { ap_close(); return; }   // повторний ПКМ
    ap_load_css();
    mag_reset();
    bool switching = g_ap_is_open && gtk_revealer_get_child_revealed(GTK_REVEALER(g_ap_rev));
    if (g_ap_tick) { g_source_remove(g_ap_tick); g_ap_tick = 0; }
    if (g_ap_close_t) { g_source_remove(g_ap_close_t); g_ap_close_t = 0; }
    g_ap_is_open = true; g_ap_btn = btn;
    GtkWidget* panel = ap_build(btn, force_cls);
    g_ap_panel = panel;
    gtk_revealer_set_child(GTK_REVEALER(g_ap_rev), panel);
    gtk_revealer_set_transition_duration(GTK_REVEALER(g_ap_rev), 260);
    gtk_revealer_set_reveal_child(GTK_REVEALER(g_ap_rev), TRUE);
    // вміст проявляється з затримкою 70 мс (CSS), при перемиканні — одразу
    g_timeout_add(switching ? 1 : 16, +[](gpointer p) -> gboolean {
        if (g_ap_is_open && g_ap_panel == p) gtk_widget_add_css_class(GTK_WIDGET(p), "shown");
        return G_SOURCE_REMOVE; }, panel);
    ap_catch_create();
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

// ТЕСТОВИЙ тригер (SIGWINCH + $XDG_RUNTIME_DIR/mgos-dock-aptest = "<app-id> [клас-підміна]") — прибрати після перевірки
static void ap_test_trigger() {
    const char* rd = getenv("XDG_RUNTIME_DIR");
    std::ifstream f(std::string(rd ? rd : "/tmp") + "/mgos-dock-aptest");
    std::string id, fake; f >> id >> fake;
    if (id == "close") { ap_close(); return; }
    if (!g_dock_state) return;
    std::function<GtkWidget*(GtkWidget*)> find = [&](GtkWidget* w) -> GtkWidget* {
        for (GtkWidget* c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) {
            const char* a = (const char*)g_object_get_data(G_OBJECT(c), "app-id");
            if (a && to_lower(a).find(to_lower(id)) != std::string::npos) return c;
            if (GtkWidget* r = find(c)) return r;
        }
        return nullptr;
    };
    if (GtkWidget* b = find(g_dock_state->dock_box)) ap_open(b, fake);
}
