# Аудит застарілих файлів (кандидати на архів / видалення)

**Дата:** 2026-12-09  
**Задача:** #137  
**Режим:** лише читання (нічого не видалено і не змінено; `kiosk/` не чіпався і виключений з рекомендацій).  
**Охоплені директорії:** `~/.config/SYSui`, `~/.config/ignis`, `~/.config/hypr`, `~/.local/share/mgos/recovery`, `~` (верхній рівень), а також пов'язані кеші (`~/.cache/ignis`, `~/.cache/megumin-os`).

---

## Короткий підсумок

- **`~/.config/ignis/`** містить найбільше сміття: **20** тимчасових/бекап/diff-файлів (`_bak_*`, `_base*`, `_diff_*`, `_ops.txt`, однолітерні `_.py`, `Вставлене зображення.png`), а також **3** застарілі вихідники (`about.py`, `notificationsDUNST.py`, `cc.cpp`). Через `sync_from_system.sh` ці ж файли потрапляють у `recovery/configs/ignis/`.
- **`~` (верхній рівень)** містить старі інсталяційні логи (`mgOS_install_*.log`), одноразові звіти/аудити (`mgOS_*.md`), давні бекапи (`waybar_backup/`, `eww/`, `dotfiles/`, `.firefox_session_backup_*`, `AGENTS.md.bak-2130`), порожні `.bash_history-*.tmp`, `nano.*.save`, `nohup.out` та залишкові логи/дампи.
- **`~/.config/hypr/`** має **4–5** невикористовуваних конфігів/скриптів часів до SYSui/awww (`hyprpaper.hl`, `colors-hyprland.hl`, `scripts/powermenu.sh`, `scripts/doki-dashboard.sh`, `binds.html`).
- **`~/.config/SYSui/`** чиста; єдині кандидати — `data/style.css` (стара копія стилів Ignis) та `scripts/toplevel_ids.py` (не використовується).
- **`~/.local/share/mgos/recovery/`** має старий кеш інсталяції `cache/20261128_001517/` (95 МБ), бекапи `scripts/clear_ram.sh.save*`, невикористовуваний `scripts/clear_ram.sh`, застарілий опис `mgOS_visuals.txt`, а також дзеркало сміття з `~/.config/ignis/` у `configs/ignis/`.
- **`~/.cache/ignis/`** містить 39 старих `sddm_frame_*.png` (~128 МБ).

---

## 1. `~/.config/ignis/`

> Перевірено `config.py` (імпортує лише `wallpapers`, `switcher`, `mixer`, `notifications`, `settings`) та `rg` по всіх конфігах/скриптах.

| Шлях | Розмір | Чому застарілий | Впевненість |
|---|---:|---|---|
| `~/.config/ignis/_bak_settings.py` | 320 930 Б | Бекап `settings.py` (2026-11-24); не імпортується, не згадується в коді | висока |
| `~/.config/ignis/_bak_clock_popover.h` | 120 911 Б | Бекап заголовка SYSui (2026-11-24) у теці `ignis/` | висока |
| `~/.config/ignis/_bak_mgos-share` | 36 348 Б | Бекап скрипта `mgos-share` (2026-11-24) | висока |
| `~/.config/ignis/_base.py` | 320 070 Б | Базова копія для патчингу `settings.py` (ідентична `_base_999637ac.py`) | висока |
| `~/.config/ignis/_base_999637ac.py` | 320 070 Б | Дублікат базової копії для патчингу `settings.py` | висока |
| `~/.config/ignis/_base_dff4faae.py` | 320 907 Б | Проміжна базова копія для патчингу `settings.py` | висока |
| `~/.config/ignis/_diff_settings.py.txt` | 120 901 Б | Текстовий diff для `settings.py` | висока |
| `~/.config/ignis/_diff_mgos-share.txt` | 19 276 Б | Текстовий diff для `mgos-share` | висока |
| `~/.config/ignis/_diff_clock_popover.h.txt` | 5 291 Б | Текстовий diff для `clock_popover.h` | висока |
| `~/.config/ignis/_diff_build.sh.txt` | 866 Б | Текстовий diff для `build.sh` | висока |
| `~/.config/ignis/_diff_topbar.cpp.txt` | 0 Б | Порожній diff-файл | висока |
| `~/.config/ignis/_ops.txt` | 23 801 Б | Журнал/список операцій патчингу | висока |
| `~/.config/ignis/_b.py`, `_b2.py`, `_cp.py`, `_d.py`, `_g.py`, `_h.py`, `_m.py` | 335–1 418 Б (разом ~5.3 КБ) | Одноразові допоміжні скрипти патчингу/перевірок; ніде не імпортуються | висока |
| `~/.config/ignis/Вставлене зображення.png` | 13 217 Б | Випадково вставлений скріншот (2026-11-24); у коді не згадується | висока |
| `~/.config/ignis/cc.cpp` | 15 700 Б | Старий прототип C++ Control Center (2026-11-24); замінено на `SYSui/src/cc.cpp` | висока |
| `~/.config/ignis/about.py` | 9 134 Б | У `config.py` закоментовано (`# замінено на SYSui about_osd (C++)`); ніде не імпортується | висока |
| `~/.config/ignis/notificationsDUNST.py` | 3 159 Б | Старий варіант сповіщень; `config.py` імпортує `notifications`, grep посилань не знайшов | висока |

---

## 2. `~/.config/SYSui/`

> Перевірено `build.sh` (усі 15 C++ модулів і 2 C-утиліти активні), `hyprland.conf` та `rg` по коду.

| Шлях | Розмір | Чому застарілий | Впевненість |
|---|---:|---|---|
| `~/.config/SYSui/data/style.css` | 15 965 Б | Стара копія `~/.config/ignis/style.css` (класи `.ignis-bar-*`); grep у `SYSui/` посилань не знаходить | висока |
| `~/.config/SYSui/scripts/toplevel_ids.py` | 2 499 Б | Допоміжний скрипт (2026-11-24); grep не знаходить жодного посилання (активний лише `toplevel_shot.py` у `genie_osd.cpp`) | середня |

---

## 3. `~/.config/hypr/`

> Перевірено `hyprland.conf` та `rg` по `~/.config`, `~/.local/share/mgos/recovery`, `~/.local/bin`.

| Шлях | Розмір | Чому застарілий | Впевненість |
|---|---:|---|---|
| `~/.config/hypr/hyprpaper.hl` | 456 Б | Конфіг для `hyprpaper` з неіснуючим шляхом `~/Pictures/walpers/hyprland_kath.png`; шпалери працюють через `awww`/`mpvpaper`/`pixel_wallpaper` | висока |
| `~/.config/hypr/colors-hyprland.hl` | 567 Б | Шаблон pywal (`rgb({foreground.strip})`); `hyprland.conf` підключає `~/.cache/wal/colors-hyprland.conf`, а не цей файл | висока |
| `~/.config/hypr/scripts/powermenu.sh` | 447 Б | Меню живлення на `wofi --show dmenu`; замінено на `SYSui/bin/powermenu_osd`, grep посилань не знайшов | висока |
| `~/.config/hypr/scripts/doki-dashboard.sh` | 699 Б | Старий bash-дашборд; замінено на `SYSui/bin/dashboard`, grep посилань не знайшов | висока |
| `~/.config/hypr/binds.html` | 42 931 Б | Статична HTML-шпаргалка хоткеїв (згадує `ignis init` як панель/launcher); grep не знаходить посилань із конфігів чи UI | середня |

---

## 4. `~/.local/share/mgos/recovery/`

> Примітка: `kiosk/` не перевірявся на видалення і не входить до списку.

| Шлях | Розмір | Чому застарілий | Впевненість |
|---|---:|---|---|
| `~/.local/share/mgos/recovery/cache/20261128_001517/` | ~95 МБ | Знімок кешу інсталятора/пакунків від 2026-11-28; grep у репо посилань не знаходить | висока |
| `~/.local/share/mgos/recovery/scripts/clear_ram.sh.save` | 487 Б | Бекап nano від 2025-06-22 (скопійовано з `/usr/local/bin` через `sync_from_system.sh`) | висока |
| `~/.local/share/mgos/recovery/scripts/clear_ram.sh.save.1` | 4 591 Б | Бекап nano від 2025-06-24 | висока |
| `~/.local/share/mgos/recovery/scripts/clear_ram.sh` | 4 589 Б | Старий скрипт очищення RAM (2025-06-22); grep не знаходить жодного виклику, замінено механізмом `mgos-zram` / `mgos-pageout` | середня |
| `~/.local/share/mgos/recovery/configs/ignis/_bak_*`, `_base*`, `_diff_*`, `_ops.txt`, `_*.py`, `cc.cpp`, `about.py`, `notificationsDUNST.py`, `Вставлене зображення.png` | ~1.3 МБ | Дзеркальні копії сміття з `~/.config/ignis/`, які `sync_from_system.sh` синхронізує, бо патерни `_bak_*`/`_base*`/`_diff_*` відсутні в `EXCL` | висока |
| `~/.local/share/mgos/recovery/mgOS_visuals.txt` | 6 529 Б | Застарілий опис архітектури від 2026-11-09 (описує `swww`/`swaybg`/старий Ignis замість `awww`/`SYSui`); ніде не згадується | середня |
| `~/.local/share/mgos/recovery/docs/RAM_PROTECTION_PLAN.md` | 9 410 Б | Одноразовий план від 2026-11-15 («тільки план, нічого не змінено»); можна перенести в архів після виконання/актуалізації | середня |

---

## 5. `~` (верхній рівень `/home/doki/`)

> Особисті файли користувача (напр. `ґ.pdf`, `ДЗ №1...pdf`, `Arduino/`, `Documents/` тощо) не включалися.

| Шлях | Розмір | Чому застарілий | Впевненість |
|---|---:|---|---|
| `~/AGENTS.md.bak-2130` | 17 288 Б | Бекап `AGENTS.md` від 2026-11-16 | висока |
| `~/nano.27134.save`, `~/nano.27403.save` | 42 Б, 44 Б | Залишкові аварійні файли `nano` від 2025-02-15 (власник `root`) | висока |
| `~/.bash_history-01474.tmp`, `-01590.tmp`, `-06036.tmp`, `-29576.tmp`, `-52588.tmp` | 0 Б (5 файлів) | Порожні тимчасові файли історії bash (2025–2026) | висока |
| `~/auto_freeze_debug.log` | 1 Б | Порожній/однобайтовий дебаг-лог від 2025-06-22 | висока |
| `~/ignis_settings_error.log` | 1 460 Б | Старий лог помилок `settings.py` від 2026-04-16 | висока |
| `~/nohup.out` | 60 971 Б | Залишковий `nohup.out` від 2025-12-23 | висока |
| `~/prefs.js.pre-power-20261206` | 33 215 Б | Бекап налаштувань Firefox перед тестом живлення (2026-12-06) | висока |
| `~/ystemctl --user restart pipewire pipewire-pulse` | 3 802 Б | Файл із помилкою в назві (2025-02-19, імовірно випадковий редирект/збереження) | висока |
| `~/mgOS_install_*.log` (11 файлів) | ~227 КБ сумарно | Старі логи запусків інсталятора за 2026-11-04 — 2026-11-28 | висока |
| `~/mgOS_AUDIT_2026-11-28.md`, `~/mgOS_INSTALLER_REVIEW.md`, `~/mgOS_LOWEND_fable.md`, `~/mgOS_REVIEW_fable.md`, `~/mgos_trackpad_haptics_research.md` | ~53.8 КБ сумарно | Разові звіти/рев'ю/дослідження від 2026-11-24 — 2026-11-29 (кандидати в архів) | середня |
| `~/crewhub_dump.txt` | 21 591 Б | Одноразовий дамп від 2026-11-16 | середня |
| `~/test.wav` | 882 044 Б | Тестовий аудіофайл від 2025-02-19 | середня |
| `~/history.json`, `~/files.db` | 21 698 Б, 12 288 Б | Старі файли даних (жовтень–грудень 2025) | середня |
| `~/waybar_backup/` | 32 КБ | Бекап конфігів `waybar` від 2025-03-03 (`waybar` вимкнено в `hyprland.conf`) | висока |
| `~/eww/` | 6.9 МБ | Старі віджети `eww` (2026-09-21), замінені на Ignis/SYSui | висока |
| `~/wofi-wifi-menu/` | 140 КБ | Старий скрипт Wi-Fi меню для `wofi` (2025-04-18) | висока |
| `~/sf-symbols-pkg/` | 0 Б (порожня) | Порожня тека від 2025-03-09 | висока |
| `~/.firefox_session_backup_1790447501/`, `~/firefox_tab_recovery_backup/` | 812 КБ + 14 МБ | Одноразові бекапи сесій Firefox від 2026-09-26 | середня |
| `~/dotfiles/` | 128 МБ | Старі dotfiles від 2025-02-23 | середня |
| `~/WhiteSur-icon-theme/`, `~/MacTahoe-icon-theme/`, `~/GTK-themes-icons/` | 168 МБ + 165 МБ + 323 МБ | Вихідні репо/архіви тем (іконки вже встановлені в систему/теми) | середня |

---

## 6. Кеші (`~/.cache/ignis`, `~/.cache/megumin-os`)

| Шлях | Розмір | Чому застарілий | Впевненість |
|---|---:|---|---|
| `~/.cache/ignis/sddm_frame_*.png` (39 файлів) | ~128 МБ | Кешовані кадри для SDDM від 2026-11-11 — 2026-11-28 (активний — `sddm_frame.png`) | середня |
| `~/.cache/megumin-os/wp_poster_pixel.png` | 43 183 Б | Постер піксельних шпалер від 2026-11-20 (поточний — `wp_poster.jpg`) | середня |

---

## Рекомендації (що робити далі, без автоматичного видалення)

1. Насамперед почистити `~/.config/ignis/` від 20 тимчасових/бекап/diff-файлів та додати `_bak_*`, `_base*`, `_diff_*`, `_ops.txt` в `EXCL` у `sync_from_system.sh`, щоб вони не дублювалися в `recovery/configs/ignis/`.
2. Видалити або заархівувати старі логи `~/mgOS_install_*.log`, `~/AGENTS.md.bak-2130`, `~/nano.*.save`, `~/.bash_history-*.tmp`, `~/nohup.out` і помилковий файл `~/ystemctl --user restart pipewire pipewire-pulse`.
3. Перевірити та заархівувати `recovery/cache/20261128_001517/` (95 МБ) і старі директорії тем/бекапів у `~` (`~/dotfiles/`, `~/eww/`, `~/waybar_backup/`, `~/GTK-themes-icons/` тощо).
