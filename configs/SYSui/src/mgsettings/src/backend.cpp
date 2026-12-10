#include "backend.h"
#include <atomic>
#include <thread>
#include <algorithm>
#include <cmath>
#include <QDateTime>
#include <QRegularExpression>
#include <QStandardPaths>

QList<Pack> ICON_PACKS, CURSOR_PACKS;
QJsonObject PANEL_DEFAULTS, TP_DEFAULTS, MK_DEFAULTS, BLUR_DEFAULTS, SOUND_DEFAULTS;
const QString MM_PARAMS = "/sys/module/hid_magicmouse/parameters";
const QString MK_PARAMS = "/sys/module/hid_apple/parameters";
QList<BlurSpec> BLUR_SPEC;
QList<BlurBool> BLUR_BOOL;
QString BLUR_FILE;
QList<double> SCALE_CANDIDATES;
QString DISPLAY_OVERRIDES, MGOS_FAN, FAN_CURVE_FILE, MFG_CFG, MFG_RUN, MFG_DEFAULT_DLL, KBD_LED;
QList<QPair<int, int>> FAN_CURVE_DEFAULT;
QList<FanBand> FAN_BANDS;
QStringList MFG_DLL_NAMES;
QList<SoundEvent> SOUND_EVENTS;
NamePairs PIXEL_STYLES, PIXEL_STYLES_WP;

static const QStringList STEAM_TOOLS = {"proton", "steam linux runtime", "steamworks", "steamvr"};
static QList<QPair<QString, QPair<QString, QString>>> EXEC_RULES;   // підрядок → (опис, категорія)
static QHash<QString, QString> KEYNAMES, DIR_UA;
static QList<QPair<int, QString>> MODBITS;

static void mergeObj(QJsonObject &dst, const QJsonObject &src) { for (auto it = src.begin(); it != src.end(); ++it) dst[it.key()] = it.value(); }

void initBackend() {
    static bool done = false;
    if (done) return;
    done = true;
    const QString vl = "git clone --depth 1 https://github.com/vinceliuice/%1.git /tmp/mgos-%1 && cd /tmp/mgos-%1 && ./install.sh; rm -rf /tmp/mgos-%1; echo; read -p 'Готово — Enter'";
    ICON_PACKS = {{"MacTahoe", "Іконки macOS 26", vl.arg("MacTahoe-icon-theme")},
                  {"WhiteSur", "Іконки в стилі macOS Big Sur", vl.arg("WhiteSur-icon-theme")},
                  {"Tela", "Яскраві плоскі іконки", vl.arg("Tela-icon-theme")},
                  {"Colloid", "М'які заокруглені іконки", vl.arg("Colloid-icon-theme")},
                  {"Papirus", "Популярна тема (пакет pacman)", "sudo pacman -S --needed papirus-icon-theme; read -p 'Готово — Enter'"}};
    CURSOR_PACKS = {{"WhiteSur cursors", "Курсори macOS", vl.arg("WhiteSur-cursors")},
                    {"Bibata", "Сучасні курсори (AUR)", "yay -S --needed bibata-cursor-theme-bin; read -p 'Готово — Enter'"}};
    PANEL_DEFAULTS = QJsonObject{
        {"accent_mode", "wal"}, {"accent_color", "#9929CF"}, {"animations", true},
        {"topbar_style", "bubbles"}, {"topbar_opacity", 80}, {"topbar_border", true}, {"topbar_lang", "flag"},
        {"dock_opacity", 80}, {"dock_border", true}, {"dock_border_style", "subtle"}, {"dock_border_opacity", 100},
        {"dock_icon_size", 38}, {"dock_magnify", true}, {"dock_magnify_pct", 160}, {"dock_reserve", false}, {"dock_minimize_drag", true}, {"dock_stash_layout", "grid"},
        {"cc_opacity", 78}, {"watchdog", true}, {"sys_popups", true},
        {"dock_files", true}, {"dock_files_source", "both"}, {"dock_files_count", 4}, {"dock_files_days", 3},
        {"dock_q_stash", false}, {"dock_stash_zram", true}, {"dock_recent", true}, {"dock_fx3d", true}, {"dock_sysmon", true}, {"dock_recent_count", 15},
        {"osd_position", "bottom"}, {"notify_position", "bottom"}, {"osd_beta", false},
        {"sddm_theme", "pixel"}, {"sddm_bg_mode", "wallpaper"}, {"sddm_pixel_size", 6}, {"sddm_dim", 25}, {"sddm_blur", false},
        {"sddm_clock_style", "wave"}, {"sddm_clock24", true}, {"sddm_seconds", true}, {"sddm_pixel_avatar", false},
        {"topbar_power", true}, {"panel_font", "SF Pro Display"}, {"pixel_style", "waves"}, {"eco_fs_blur", true}};
    TP_DEFAULTS = QJsonObject{
        {"tp_speed", 62}, {"tp_accel", "adaptive"}, {"tp_noaccel", false}, {"tp_tap", true}, {"tp_secondary", "fingers"}, {"tp_tap_drag", true},
        {"tp_drag_lock", false}, {"tp_dwt", false}, {"tp_middle", false}, {"tp_natural", false}, {"tp_scroll", 80},
        {"tp_swipe_invert", false}, {"tp_swipe_dist", 300}, {"tp_swipe_new", true}, {"tp_swipe_forever", true},
        {"tp_swipe_down", "minimize"}, {"tp_min_dist", 300}, {"genie_squash", true}, {"genie_grow", true}, {"genie_speed", 100}, {"genie_anim", true},
        {"tp_swipe_up", "fullscreen"}, {"tp_tap3", "runner"}, {"tp_tap3_force", 0}, {"dock_stash_cards", true},
        {"kb_delay", 250}, {"kb_rate", 35},
        {"ms_speed", 65}, {"ms_accel", "flat"}, {"ms_natural", false}, {"ms_scroll", 100}, {"ms_left", false},
        {"mm_speed", 70}, {"mm_accel", "adaptive"}, {"mm_natural", true},
        {"mm_scroll", true}, {"mm_scroll_speed", 32}, {"mm_scroll_accel", true}, {"mm_middle", false}, {"mm_left", false}};
    MK_DEFAULTS = QJsonObject{{"mk_fnmode", 1}, {"mk_swap_opt_cmd", 0}, {"mk_swap_ctrl_cmd", 0}, {"mk_swap_fn_leftctrl", 0}, {"mk_iso_layout", -1}};
    mergeObj(TP_DEFAULTS, MK_DEFAULTS);

    BLUR_FILE = hp(".config/hypr/blur-user.conf");
    BLUR_SPEC = {
        {"blur_size", "size", 1, 20, 1, "Радіус", "Наскільки сильно розмите те, що під склом"},
        {"blur_passes", "passes", 1, 6, 1, "Проходи", "Більше — м'якше розмиття, але більше навантаження на GPU"},
        {"blur_noise", "noise", 0, 100, 0.001, "Зернистість", "Легкий шум, як матове скло (0 — ідеально гладко)"},
        {"blur_contrast", "contrast", 0, 200, 0.01, "Контраст", "Контраст розмитого фону"},
        {"blur_brightness", "brightness", 0, 200, 0.01, "Яскравість", "Темніше чи світліше скло"},
        {"blur_vibrancy", "vibrancy", 0, 100, 0.01, "Насиченість", "Кольори крізь скло, як vibrancy у macOS"},
        {"blur_vibrancy_dark", "vibrancy_darkness", 0, 100, 0.01, "Насиченість темних тонів", ""}};
    BLUR_BOOL = {
        {"blur_popups", "popups", "Розмиття меню і спливаючих вікон", "", true},
        {"blur_special", "special", "Розмиття на спеціальному робочому столі", "Scratchpad / special workspace", true},
        {"blur_xray", "xray", "Рентген", "Плаваючі вікна розмивають лише шпалери — швидше, але менш реалістично", false}};
    BLUR_DEFAULTS = QJsonObject{{"blur_size", 5}, {"blur_passes", 4}, {"blur_noise", 12}, {"blur_contrast", 89}, {"blur_brightness", 100},
                                {"blur_vibrancy", 17}, {"blur_vibrancy_dark", 0}, {"blur_popups", true}, {"blur_special", true}, {"blur_xray", false}};
    SCALE_CANDIDATES = {1, 1.2, 1.25, 4.0 / 3, 1.5, 1.6, 5.0 / 3, 2, 2.4, 2.5, 3};
    DISPLAY_OVERRIDES = hp(".config/mgos/display.conf");
    MGOS_FAN = hp(".local/bin/mgos-fan");
    FAN_CURVE_FILE = hp(".config/mgos/fan-curve.conf");
    FAN_CURVE_DEFAULT = {{40, 10}, {55, 35}, {70, 60}, {85, 90}};
    FAN_BANDS = {{0, 25, "Економ"}, {25, 50, "Тихий"}, {50, 75, "Баланс"}, {75, 100, "Макс"}};
    MFG_CFG = hp(".config/mfg-unlocker/config.json");
    MFG_RUN = hp(".local/bin/mfg-unlocker-run");
    MFG_DEFAULT_DLL = hp(".local/share/mfg-unlocker/MFGUnlocker.dll");
    MFG_DLL_NAMES = {"version.dll", "winmm.dll", "dinput8.dll", "dxgi.dll", "d3d12.dll", "d3d11.dll", "dsound.dll",
                     "wininet.dll", "winhttp.dll", "binkw64.dll", "bink2w64.dll", "xinput1_3.dll", "xinput1_4.dll"};
    MODBITS = {{64, "Super"}, {4, "Ctrl"}, {8, "Alt"}, {1, "Shift"}, {2, "Caps"}, {32, "Mod3"}, {128, "Mod5"}};
    KEYNAMES = {{"mouse:272", "ЛКМ"}, {"mouse:273", "ПКМ"}, {"mouse:274", "Коліщатко"}, {"mouse_down", "Коліщатко ↓"},
                {"mouse_up", "Коліщатко ↑"}, {"SPACE", "Space"}, {"ESCAPE", "Esc"}, {"RETURN", "Enter"}, {"Alt_L", "Alt"},
                {"XF86AudioRaiseVolume", "Гучн +"}, {"XF86AudioLowerVolume", "Гучн −"}, {"XF86AudioMute", "Без звуку"},
                {"XF86AudioPlay", "▶︎❙❙"}, {"XF86AudioNext", "⏭"}, {"XF86AudioPrev", "⏮"}, {"XF86MonBrightnessUp", "Яскр +"},
                {"XF86MonBrightnessDown", "Яскр −"}, {"Print", "PrtSc"}, {"left", "←"}, {"right", "→"}, {"up", "↑"}, {"down", "↓"},
                {"l", "←"}, {"r", "→"}, {"u", "↑"}, {"d", "↓"}, {"fn", "Fn"}};
    DIR_UA = {{"l", "ліворуч"}, {"r", "праворуч"}, {"u", "вгору"}, {"d", "вниз"}, {"left", "ліворуч"}, {"right", "праворуч"}, {"up", "вгору"}, {"down", "вниз"}};
    auto R = [](const char *s, const char *d, const char *c) { EXEC_RULES.append({s, {d, c}}); };
    R("toggle-window launcher", "Запуск програм (Ignis)", "Застосунки"); R("runner.sock", "Пошук і запуск (Runner)", "Застосунки");
    R("powermenu.sock", "Меню вимкнення", "Система"); R("clipboard.sock", "Історія буфера обміну", "Система");
    R("cc.sock", "Центр керування", "Система"); R("about.sock", "Про систему (вікно)", "Система");
    R("wallpapers.sock", "Шпалери", "Оформлення"); R("settings.py", "Налаштування", "Система"); R("mgsettings", "Налаштування", "Система");
    R("dispatch exit", "Вийти з Hyprland", "Система"); R("mgos-close", "Сховати вікно в сховище доку (програма лишається відкритою)", "Вікна");
    R("hyprctl kill", "Примусово закрити вікно (клікнути по ньому)", "Вікна");
    R("togglefloating", "Плаваюче вікно 1000×600", "Вікна"); R("Toggled All Float", "Плаваючий режим для всіх", "Вікна");
    R("resurrect.sh", "Відновити сесію Hyprland", "Система"); R("toggle-power-save", "Режим енергозбереження", "Система");
    R("toggle-mode.sh", "Перемкнути режим mgOS", "Система"); R("dunstctl close-all", "Закрити всі сповіщення", "Система");
    R("slurp", "Знімок області → буфер", "Знімки екрана"); R("grim - | wl-copy", "Знімок екрана → буфер", "Знімки екрана");
    R("grim ~/Pictures", "Знімок екрана → ~/Pictures/screenshots", "Знімки екрана"); R("dunst/screenshot", "Сповіщення про знімок", "Знімки екрана");
    R("flameshot", "Flameshot (редактор знімка)", "Знімки екрана"); R("hyprpicker -a", "Піпетка кольору", "Знімки екрана");
    R("set-mute", "Вимкнути / увімкнути звук", "Звук і медіа"); R("5%+", "Гучніше", "Звук і медіа"); R("5%-", "Тихіше", "Звук і медіа");
    R("play-pause", "Відтворення / пауза", "Звук і медіа"); R("media.sh next", "Наступний трек", "Звук і медіа");
    R("media.sh previous", "Попередній трек", "Звук і медіа"); R("echo up", "Яскравість екрана +", "Звук і медіа");
    R("echo down", "Яскравість екрана −", "Звук і медіа"); R("mpv \"$(wl-paste)\"", "Відкрити посилання з буфера в mpv", "Застосунки");
    R("claude", "Claude (термінал)", "Застосунки"); R("fastfetch", "Термінал з fastfetch", "Застосунки");
    R("btop", "Диспетчер процесів (btop)", "Застосунки"); R("bluetuith", "Bluetooth у терміналі", "Застосунки");
    R("fish -c yy", "Файли (yazi)", "Застосунки"); R("nautilus", "Файли (Nautilus)", "Застосунки");
    R("cool-retro-term", "Ретро-термінал", "Застосунки"); R("SLOWSHELL", "SlowShell", "Застосунки"); R("firefox", "Firefox", "Застосунки");
    R("wezterm", "Термінал (WezTerm)", "Застосунки"); R("wofi", "Wofi", "Застосунки"); R("killall waybar", "Сховати Waybar", "Оформлення");
    R("waybar", "Показати Waybar", "Оформлення"); R("timeWALL", "Шпалери за часом доби", "Оформлення");
    R("switcher", "Перемикач вікон", "Вікна"); R("ignis", "Ignis", "Система");

    const QStringList leds = QDir("/sys/class/leds").entryList({"*kbd_backlight*"}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    KBD_LED = leds.value(0);
    SOUND_EVENTS = {
        {"message-new-instant", "Сповіщення", "Нове повідомлення, нагадування"},
        {"desktop-login", "Вхід у систему", "Після входу в mgOS"},
        {"desktop-logout", "Вихід і вимкнення", "Перед вимкненням і перезапуском (вимкнено — без затримки)"},
        {"power-plug", "Зарядку підключено", ""}, {"power-unplug", "Зарядку відключено", ""},
        {"audio-volume-change", "Зміна гучності", "Тихий «тік» клавішами гучності"},
        {"screen-capture", "Знімок екрана", "Shift+Print, Alt+F12, Super+Shift+S"},
        {"device-added", "Пристрій підключено", "USB"}, {"device-removed", "Пристрій відключено", "USB"},
        {"bt-c2", "BT підключено: Краплі", ""}, {"bt-d2", "BT відключено: Краплі", ""},
        {"bt-c4", "BT підключено: Дерево", ""}, {"bt-d4", "BT відключено: Дерево", ""},
        {"complete", "Готово", "Завершене завантаження, копіювання"}, {"dialog-warning", "Попередження", ""},
        {"dialog-error", "Помилка", ""}, {"trash-empty", "Кошик очищено", ""}, {"battery-low", "Низький заряд", ""},
        {"message-sent-instant", "Надіслано", "Файл чи повідомлення пішли"}};
    SOUND_DEFAULTS = QJsonObject{{"sounds_enabled", true}, {"sounds_volume", 70}, {"sound_theme", "mgos"}, {"sounds_input", false}};

    PIXEL_STYLES = {{"waves", "Хвилі"}, {"aurora", "Аврора"}, {"horizon", "Захід сонця"}, {"virus", "Вірус"}, {"eq", "Еквалайзер"},
                    {"rain", "Піксельний дощ"}, {"life", "Гра «Життя»"}, {"lava", "Плазма-лампа"}, {"abyss", "Біолюмінесценція"}, {"skyline", "Skyline"}};
    PIXEL_STYLES_WP = PIXEL_STYLES;
    PIXEL_STYLES_WP += NamePairs{{"blackhole", "Чорна діра"}, {"neoncity", "Неонове місто"}, {"rooftop", "Дах"}, {"vortex", "Гіперпростір"},
                                 {"synthwave", "Ретровейв"}, {"crystal", "Кристали"}, {"attractor", "Дивний атрактор"}, {"tower", "Вежа"},
                                 {"riftportal", "Розлом"}, {"voidfield", "Зоряна безодня"}, {"torus", "Бублик"}, {"knot", "Вузол"}, {"clouds", "Хмари"}};

    // «Заводські» значення mgOS = знімок налаштувань автора (defaults.json); кнопки «За замовчуванням» повертають саме до них.
    QJsonObject fd = readJsonFile(hp(".config/megumin-os/defaults.json"));
    for (QJsonObject *table : {&PANEL_DEFAULTS, &TP_DEFAULTS, &BLUR_DEFAULTS, &SOUND_DEFAULTS})
        for (const QString &k : table->keys())
            if (fd.contains(k) && fd[k].type() == (*table)[k].type()) (*table)[k] = fd[k];
}

NamePairs list_themes(const QString &kind) {
    QMap<QString, QString> out;
    for (const QString &base : {QString("/usr/share/icons"), hp(".local/share/icons"), hp(".icons")}) {
        QDir bd(base);
        if (!bd.exists()) continue;
        for (const QString &d : bd.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            QString path = base + "/" + d;
            if (d == "default" || d == "hicolor" || d == "locolor") continue;
            bool hasCur = QDir(path + "/cursors").exists();
            QString idx = path + "/index.theme";
            if (kind == "cursors") { if (hasCur) out[d] = d; }
            else if (QFile::exists(idx)) {
                const QStringList lines = readText(idx).split('\n');
                bool dirs = false; QString name = d;
                for (const QString &l : lines) {
                    if (l.startsWith("Directories=") && l.trimmed().size() > 13) dirs = true;
                    if (l.startsWith("Name=") && name == d) name = l.mid(5).trimmed();
                }
                if (dirs) out[d] = name.toLower() == d.toLower() ? name : QString("%1 (%2)").arg(name, d);
            }
        }
    }
    NamePairs r;
    for (auto it = out.begin(); it != out.end(); ++it) r.append({it.key(), it.value()});
    std::sort(r.begin(), r.end(), [](auto &a, auto &b) { return a.second.toLower() < b.second.toLower(); });
    return r;
}

QString gsettings_get(const QString &key) {
    QString s = runCapture("gsettings", {"get", "org.gnome.desktop.interface", key}, 1000).trimmed();
    if (s.startsWith('\'')) s.remove(0, 1);
    if (s.endsWith('\'')) s.chop(1);
    return s;
}

void set_gtk_ini(const QString &key, const QString &value) {
    for (const char *v : {"gtk-3.0", "gtk-4.0"}) {
        QString f = hp(QString(".config/%1/settings.ini").arg(v));
        QStringList lines = QFile::exists(f) ? readText(f).split('\n') : QStringList{"[Settings]"};
        while (!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
        bool done = false;
        for (QString &l : lines)
            if (l.section('=', 0, 0).trimmed() == key) { l = key + "=" + value; done = true; }
        if (!done) lines << key + "=" + value;
        writeFileAtomic(f, (lines.join('\n') + "\n").toUtf8());
    }
}

QString sync_sddm_path() {
    const QString p = "/usr/local/lib/mgos/sync_sddm.sh";
    return QFileInfo(p).isExecutable() ? p : hp(".config/megumin-os/sync_sddm.sh");
}

// ---- розмиття ----
QString blur_value(const QString &key, const QJsonValue &raw) {
    for (const auto &b : BLUR_SPEC)
        if (b.key == key) {
            double v = raw.toDouble() * b.mul;
            return b.mul == 1 ? QString::number(int(v)) : QString::number(v, 'f', 4);
        }
    return raw.toBool() || (raw.isDouble() && raw.toDouble() != 0) ? "true" : "false";
}
QString blur_option(const QString &key) {
    for (const auto &b : BLUR_SPEC) if (b.key == key) return b.opt;
    for (const auto &b : BLUR_BOOL) if (b.key == key) return b.opt;
    return {};
}
void write_blur_conf(const QJsonObject &s) {
    QStringList lines = {"# ━━ mgOS: розмиття з «Налаштувань» → Вигляд. Файл перезаписується. ━━", "decoration {", "    blur {",
                         QString("        enabled = %1").arg(s.value("hyprland_blur").toBool(true) ? "true" : "false")};
    for (const auto &b : BLUR_SPEC) lines << QString("        %1 = %2").arg(b.opt, blur_value(b.key, s.contains(b.key) ? s[b.key] : BLUR_DEFAULTS[b.key]));
    for (const auto &b : BLUR_BOOL) lines << QString("        %1 = %2").arg(b.opt, blur_value(b.key, s.contains(b.key) ? s[b.key] : BLUR_DEFAULTS[b.key]));
    lines << "    }" << "}";
    writeFileAtomic(BLUR_FILE, (lines.join('\n') + "\n").toUtf8());
    QString hc = hp(".config/hypr/hyprland.conf");
    QString t = readText(hc);
    if (!t.isEmpty() && !t.contains("blur-user.conf")) {
        QFile f(hc);
        if (f.open(QIODevice::Append)) f.write("\nsource = ~/.config/hypr/blur-user.conf    # розмиття з Налаштувань\n");
    }
}

// ---- екран ----
QString fmt_scale(double x) {
    QString s = QString::number(x, 'f', 6);
    while (s.endsWith('0')) s.chop(1);
    if (s.endsWith('.')) s.chop(1);
    return s;
}
bool scale_ok(int w, int h, double x) {
    long n = std::lround(x * 120);
    return n > 0 && (long(w) * 120) % n == 0 && (long(h) * 120) % n == 0;
}
QJsonArray hypr_monitors() { return QJsonDocument::fromJson(runCapture("hyprctl", {"monitors", "-j"}, 1000).toUtf8()).array(); }

// ---- вентилятор ----
static std::atomic<int> g_gpuT{-1};
static std::atomic<qint64> g_gpuTs{0};
static std::atomic<bool> g_gpuBusy{false};
static int gpu_temp() {   // nvidia-smi у фоновому потоці, кеш 10 с — UI не чекає
    qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (!g_gpuBusy && now - g_gpuTs > 10000 && !QStandardPaths::findExecutable("nvidia-smi").isEmpty()) {
        g_gpuBusy = true;
        std::thread([] {
            QString out = runCapture("nvidia-smi", {"--query-gpu=temperature.gpu", "--format=csv,noheader,nounits"}, 4000).trimmed();
            bool ok = false; int t = int(out.split('\n').value(0).toDouble(&ok));
            g_gpuT = ok ? t : -1;
            g_gpuTs = QDateTime::currentMSecsSinceEpoch(); g_gpuBusy = false;
        }).detach();
    }
    return g_gpuT;
}
QString temp_color(int t) { return t < 60 ? "#30d158" : t < 80 ? "#ff9f0a" : "#ff453a"; }

FanStatus fan_status() {   // напряму з sysfs, БЕЗ процесів (викликається раз на 2 с з UI-потоку)
    auto rd = [](const QString &p, const QString &def = "") { QString t = readText(p).trimmed(); return t.isEmpty() ? def : t; };
    FanStatus st;
    for (const QString &h : QDir("/sys/class/hwmon").entryList({"hwmon*"}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        QString b = "/sys/class/hwmon/" + h;
        QString name = rd(b + "/name");
        if (name == "acpi_fan") st.rpm = rd(b + "/fan1_input", "0");
        else if (name == "coretemp") st.temp = QString::number(rd(b + "/temp1_input", "0").toInt() / 1000);
        else if (name == "nvme") { bool ok; int v = rd(b + "/temp1_input").toInt(&ok); if (ok && v > 0) st.sensors.append({"NVMe", v / 1000}); }
    }
    int g = gpu_temp();
    if (g > 0) st.sensors.prepend({"GPU", g});
    const QString pp = "/sys/firmware/acpi/platform_profile";
    st.profile = rd(pp);
    st.mode = rd(hp(".config/mgos/fan.conf"), "auto");
    st.writable = QFileInfo(pp).isWritable() ? "1" : "0";
    st.split = QFile::exists("/etc/systemd/system/power-profiles-daemon.service.d/mgos-fan.conf") ? "0" : "1";
    return st;
}
QList<QPair<int, int>> load_fan_curve() {
    QList<QPair<int, int>> pts;
    for (const QString &l : readText(FAN_CURVE_FILE).split('\n')) {
        QString t = l.trimmed();
        if (t.isEmpty() || !t[0].isDigit()) continue;
        const QStringList f = t.split(QRegularExpression("\\s+"));
        if (f.size() >= 2) pts.append({f[0].toInt(), f[1].toInt()});
    }
    std::sort(pts.begin(), pts.end());
    return pts.size() >= 2 ? pts : FAN_CURVE_DEFAULT;
}
void save_fan_curve(const QList<QPair<int, int>> &pts) {
    QString s = "# mgOS: крива кулера (°C  відсоток). 0–25 економ · 25–50 тихий · 50–75 баланс · 75–100 макс\n";
    for (auto &p : pts) s += QString("%1 %2\n").arg(p.first).arg(p.second);
    writeFileAtomic(FAN_CURVE_FILE, s.toUtf8());
}

// ---- mfg / steam ----
QJsonObject mfg_load() {
    QJsonObject c = readJsonFile(MFG_CFG);
    if (!c.contains("mod_dll")) c["mod_dll"] = MFG_DEFAULT_DLL;
    if (!c.contains("ask")) c["ask"] = true;
    if (!c.contains("timeout_default")) c["timeout_default"] = true;
    if (!c.contains("games")) c["games"] = QJsonObject();
    return c;
}
void mfg_save(const QJsonObject &c) { writeFileAtomic(MFG_CFG, QJsonDocument(c).toJson(QJsonDocument::Indented)); }

NamePairs steam_games() {
    NamePairs out; QSet<QString> seen;
    for (const QString &root : {hp(".local/share/Steam"), hp(".steam/steam"), hp(".var/app/com.valvesoftware.Steam/.local/share/Steam")}) {
        QString vdf = root + "/steamapps/libraryfolders.vdf";
        if (!QFile::exists(vdf)) continue;
        QStringList libs;
        for (const QString &ln : readText(vdf).split('\n')) {
            QString t = ln.trimmed();
            if (t.startsWith("\"path\"")) { QStringList pr = t.split('"'); if (pr.size() >= 4) libs << pr[3]; }
        }
        for (const QString &lib : libs)
            for (const QString &acf : QDir(lib + "/steamapps").entryList({"appmanifest_*.acf"}, QDir::Files)) {
                QString aid, name;
                for (const QString &ln : readText(lib + "/steamapps/" + acf).split('\n')) {
                    QStringList pr = ln.trimmed().split('"');
                    if (pr.size() >= 4) { if (pr[1] == "appid") aid = pr[3]; else if (pr[1] == "name") name = pr[3]; }
                }
                bool tool = false;
                for (const QString &t : STEAM_TOOLS) if (name.toLower().startsWith(t)) tool = true;
                if (!aid.isEmpty() && !seen.contains(aid) && !tool) { seen.insert(aid); out.append({aid, name}); }
            }
    }
    std::sort(out.begin(), out.end(), [](auto &a, auto &b) { return a.second.toLower() < b.second.toLower(); });
    return out;
}

// ---- Довідка: бінди ----
QPair<QString, QString> describe_bind(const QJsonObject &b) {
    QString d = b["dispatcher"].toString(), a = b["arg"].toString();
    if (!b["description"].toString().isEmpty()) return {b["description"].toString(), "Інше"};
    if (d == "exec") {
        for (const auto &r : EXEC_RULES) if (a.contains(r.first)) return r.second;
        QString f = a.split(' ', Qt::SkipEmptyParts).value(0).section('/', -1);
        return {a.isEmpty() ? QString("Команда") : f, "Інше"};
    }
    if (d == "workspace") return {"Робочий стіл " + a, "Робочі столи"};
    if (d == "movetoworkspace" || d == "movetoworkspacesilent")
        return {"Перенести вікно на стіл " + a + (d.endsWith("silent") ? " (без переходу)" : ""), "Робочі столи"};
    if (d == "togglespecialworkspace") return {a == "mgos-dock" ? "Сховище доку (сховані вікна)" : "Схованка (scratchpad)", "Робочі столи"};
    if (d == "workspaceopt") return {"Опція столу: " + a, "Робочі столи"};
    static const QHash<QString, QString> m = {{"killactive", "Закрити вікно"}, {"fullscreen", "На весь екран"}, {"togglefloating", "Плаваюче вікно"},
        {"togglegroup", "Згрупувати вікна (вкладки)"}, {"moveoutofgroup", "Винести вікно з групи"},
        {"changegroupactive", "Наступна вкладка групи"}, {"pin", "Закріпити поверх усіх"}};
    if (m.contains(d)) return {m[d], "Вікна"};
    auto dir = [&](const QString &x) { return DIR_UA.value(x, x); };
    if (d == "layoutmsg") return {a.contains("togglesplit") ? QString("Змінити напрям поділу") : "Розкладка: " + a, "Вікна"};
    if (d == "movefocus") return {"Фокус " + dir(a), "Вікна"};
    if (d == "movewindow") return {"Посунути вікно " + dir(a), "Вікна"};
    if (d == "swapwindow") return {"Поміняти вікно " + dir(a), "Вікна"};
    if (d == "resizeactive") return {"Змінити розмір: " + a, "Вікна"};
    if (d == "mouse") return {a.contains("move") ? QString("Перетягнути вікно") : QString("Змінити розмір мишею"), "Вікна"};
    return {(d + " " + a).trimmed(), "Інше"};
}
QStringList bind_keys(const QJsonObject &b) {
    QStringList keys;
    int mask = b["modmask"].toInt();
    for (const auto &m : MODBITS) if (mask & m.first) keys << m.second;
    QString k = b["key"].toString();
    keys << (KEYNAMES.contains(k) ? KEYNAMES[k] : KEYNAMES.contains(k.toUpper()) ? KEYNAMES[k.toUpper()] : (k.size() == 1 ? k.toUpper() : k));
    return keys;
}

KeyChips::KeyChips(const QStringList &keys, QWidget *parent) : QWidget(parent), keys_(keys) {
    f_ = uiFont(11, QFont::DemiBold);
    QFontMetrics fm(f_);
    int sum = 0;
    for (const QString &k : keys) { int w = qMax(22, fm.horizontalAdvance(k) + 14); ws_ << w; sum += w; }
    setFixedSize(sum + 14 * (keys.size() - 1) + 2, 24);
}
void KeyChips::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setFont(f_);
    qreal x = 1;
    for (int i = 0; i < keys_.size(); i++) {
        QRectF r(x, 1, ws_[i], 21);
        p.setPen(QPen(T.card_border, 1)); p.setBrush(T.field); p.drawRoundedRect(r, 5, 5);
        p.setPen(T.text); p.drawText(r, Qt::AlignCenter, keys_[i]);
        x += ws_[i];
        if (i < keys_.size() - 1) {
            p.setPen(T.text2); p.drawText(QRectF(x, 1, 14, 21), Qt::AlignCenter, "+");
            x += 14;
        }
    }
}

NamePairs list_sound_themes() {
    QMap<QString, QString> out;
    for (const QString &base : {hp(".local/share/sounds"), QString("/usr/share/sounds")})
        for (const QString &d : QDir(base).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            QString idx = base + "/" + d + "/index.theme";
            if (!QFile::exists(idx)) continue;
            QString name = d;
            for (const QString &l : readText(idx).split('\n')) if (l.startsWith("Name=")) { name = l.mid(5).trimmed(); break; }
            if (!out.contains(d)) out[d] = name;
        }
    NamePairs r;
    for (auto it = out.begin(); it != out.end(); ++it) r.append({it.key(), it.value()});
    return r;
}
