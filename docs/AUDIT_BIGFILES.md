# AUDIT_BIGFILES — файли, задорогі для читання ШІ (#138, 2026-12-10)

Лише аудит, код не змінювався. Рядки — точні (rg count). KB — **оцінка** (у воркера не було `wc -c`):
код ≈ 45–60 Б/рядок, кирилиця — 2 Б/символ. Kiosk не розглядався для поділу.

## 0. Зведення (пріоритет: P0 — одразу, P1 — скоро, P2 — коли буде нагода)

| П | Файл | Рядків | ≈KB | Дія |
|---|---|---|---|---|
| P0 | `~/.config/ignis/_bak_settings.py`, `_base.py`, `_base_dff4faae.py`, `_base_999637ac.py` (+ копії в `configs/ignis/` репо) | 4×~5400 | ~4×250 | **мотлох**: прибрати з `~/.config/ignis` і з репо (у git і так є історія). Подвоюють кожен grep по ignis. |
| P0 | `configs/ignis/_bak_clock_popover.h`, `configs/ignis/cc.cpp` (старі копії в репо) | 2235 / 429 | ~110 / 20 | мотлох, прибрати; `_b.py _b2.py _d.py _g.py _h.py _m.py _cp.py` — теж перевірити й прибрати |
| P0 | `~/AGENTS.md` | 73 | ~9 | читається **в кожен запит** → скоротити до ~15 рядків (див. §3) |
| P1 | `~/.config/ignis/settings.py` | 6315 | ~300 | ділити на модулі (§1.2) |
| P1 | `~/.config/SYSui/src/pixel_waves.h` | 4028 | ~220 | ділити на файли-стилі (§1.1) — заодно знімає конфлікти agy/Claude |
| P1 | `docs/MGOS_LOG.md` | 256 (40 рядків >250 симв.) | ~45 | архів старого (§3) |
| P2 | `~/.config/SYSui/src/dock.cpp` | 3113 | ~150 | ділити (§1.3) |
| P2 | `~/.config/SYSui/src/clock_popover.h` | 2558 | ~120 | ділити (§1.4) |
| P2 | `~/.config/SYSui/src/cc.cpp` | 2492 | ~120 | ділити (§1.5) |
| P2 | `~/.local/bin/ceo` | 2584 | ~120 | ділити на пакет (§1.8) |
| P2 | `gui/mgos_installer.cpp` / `gui/steps.sh` / `arch-installer/mgos_setup.cpp` | 2124 / 2080 / 1889 | ~100 / ~90 / ~90 | §1.7, низький пріоритет (рідко правляться) |
| — | `topbar.cpp` 1736, `sysui_common.h` 1052, `runner.cpp` 1069, `welcome.cpp` 1066 | | | межа; поки не чіпати, лише індекс (§4) |
| — | `docs/MGOS_MAP.md` 46, `AGENTS_archive.md` 77, `AGENTS_PAIRING.md` 125 | | | ок |
| — | пам'ять ceo | — | — | це SQLite `ceo.db` з FTS5, не файл → читати лише пошуком (`ceo mem search`), ніколи дампом усього |

Загальний ризик для всіх C++-поділів: `sync_from_system.sh` і `install.sh` мають копіювати **нові** файли
(перевірити, чи копіюють `src/` цілком, а не список файлів), `build.sh` — `-I src`. Після кожного поділу:
`./build.sh <ціль>` + постери/скріншоти `tests/ui_shots.sh` в обох темах.

## 1. Як ділити

### 1.1 `SYSui/src/pixel_waves.h` (4028) — P1
Майже весь файл — **один `struct Waves` (83–4026)**, тож розносити можна лише через `#include` **всередині тіла struct**
(фрагменти `.inc` без власних `#include`/namespace). Межі:

| Рядки | Частина | Власник | Новий файл |
|---|---|---|---|
| 1–82 | namespace pw, RGB, hsl/hex, easing | спільне | `pw_color.h` (звичайний хедер) |
| 83–134 | поля Waves, `enum S_*`, `style_id()` | спільне | лишити в `pixel_waves.h` |
| 135–180 / 181–226 | virus / life | спільне | `pw/s_virus.inc`, `pw/s_life.inc` |
| 227–293 / 294–436 | aurora / horizon | спільне | `pw/s_aurora.inc`, `pw/s_horizon.inc` |
| 437–665 | blackhole | спільне | `pw/s_blackhole.inc` |
| 666–1177 | neoncity `ct_*` | Claude | `pw/s_neoncity.inc` |
| 1178–1484 | rooftop `rt_*` | Claude | `pw/s_rooftop.inc` |
| 1485–1533 / 1534–1655 / 1656–1714 | vortex / synthwave / lava | agy | `pw/s_vortex.inc` … |
| 1715–1839 / 1840–1900 / 1901–1985 | abyss / crystal / attractor | agy | `pw/s_abyss.inc` … |
| 1986–2659 | tower `tw_*` | Claude | `pw/s_tower.inc` |
| 2660–2750 / 2751–2940 | riftportal / voidfield | ? | `pw/s_riftportal.inc`, `pw/s_voidfield.inc` |
| 2941–3135 | skyline `sk_*` | ? | `pw/s_skyline.inc` |
| 3136–3362 / 3363–3508 | torus+knot / clouds | ? | `pw/s_torus.inc`, `pw/s_clouds.inc` |
| 3509–3770 | mip-вибірка та ін. допоміжне | спільне | `pw/common_mip.inc` |
| 3771–3876 | рівень пікселя (dispatch) | спільне | лишити |
| 3877–4026 | `render()` | Claude | лишити |

Ризики: (а) `clock_popover.h:14` теж включає `pixel_waves.h` → копіювати `pw/` у всі місця, де лежить src;
(б) порядок оголошень у struct не важливий для методів, але важливий для `enum`/типів, що вживаються в полях — зберігати порядок include;
(в) правило AGENTS.md «спільний файл, лише додаванням» доведеться переписати: кожен агент править свій `.inc`.
Виграш: правка стилю = читати ~100–500 рядків замість 4000; конфлікти agy/Claude зникають.

### 1.2 `ignis/settings.py` (6315) — ✅ ЗРОБЛЕНО #141 (ignis/mgset/, див. MGOS_LOG)
Python, ділиться найбезпечніше: тека `ignis/mgset/` + `from mgset.x import *` у settings.py.

| Рядки | Частина | Модуль |
|---|---|---|
| 1–166 | палітри DARK/LIGHT, QSS, малювання, гліфи `G` | `mgset/theme.py` |
| 167–506 | віджети: Switch, Slider, Segmented, MacPopup, IconPreview | `mgset/widgets.py` |
| 507–1129 | константи й бекенди: теми, PIXEL_STYLES(_WP), blur, scale, fan, MFG, бінди, звуки | `mgset/backend.py` (PIXEL_STYLES_WP — окремо `mgset/styles.py`, бо його правлять агенти) |
| 1130–1823 | TouchpadBackend + прев'ю трекпада/Magic KB/Magic Mouse | `mgset/input_dev.py` |
| 1824–2029 | AppearancePicker, HSV, AccentDialog | `mgset/pickers.py` |
| 2030–2690 | DockPreview, OsdPreview, MgShareGuide | `mgset/previews.py` |
| 2691–3140 | SettingRow, картки, сайдбар, Profile/Account, FadeStacked | `mgset/cards.py` |
| 3141–3631 | шпалери: Thumbnail, моделі, делегат, AvatarPicker, ImageCropper | `mgset/wallpapers.py` |
| 3632–3853 | Mg Share helpers, `PAGES`, пошук (SideGroup/Result*) | `mgset/nav.py` |
| 3854–6238 | **клас MeguminSettings** (2400 рядків) | ядро 3854–4413 лишити; сторінки — mixin-класи: |
| 4414–4533 | профіль, Wi-Fi, BT, Mg Share | `pages_net.py` |
| 4534–4956 | оформлення, шпалери, піксельні/ASCII, екран, звук, вигляд | `pages_look.py` |
| 4957–5412 | клавіатура, хаптика, трекпад, миша, Magic Mouse/KB | `pages_input.py` |
| 5413–5961 | zram, SDDM/вхід, док, OSD, **kiosk-сторінка (5634–5736)**, панелі, живлення, система, звуки | `pages_system.py` (kiosk-частину переносити дослівно) |
| 5962–6238 | ігри/MFG, розробник, довідка, про систему, застосування шпалер | `pages_misc.py` |
| 6239–6315 | `pick_ui_font`, `headless_apply`, `__main__` | лишити |

Ризики: глобальні `T`, `ACCENT` мутуються (`apply_palette`) — після `from x import *` копії імен розійдуться →
звертатися як `theme.T`/`theme.ACCENT` або тримати їх у одному модулі; `headless_apply` (викликається скриптами) має лишитись у settings.py;
`install.sh`/`sync_from_system.sh` мають копіювати `mgset/`; AGENTS.md посилається на `settings.py → PIXEL_STYLES_WP`.

### 1.3 `SYSui/src/dock.cpp` (3113) — P2
Межі за наявними `// =====`: 1–133 налаштування/стан/історія/утиліти; 134–422 desktop-БД та іконки → `dock_icons.h`;
423–538 snapshot, Hyprland, forward-decl; 539–919 іконка, macOS-збільшення, кліки, попап вікон → `dock_mag.h`;
921–1355 update_dock, workspace, sysmon, автоприховування; 1356–1740 CSS/pywal/тема → `dock_theme.h`;
1742–1985 скрол, недавні файли → `dock_files.h`; 1988–2346 сховище → `dock_stash.h`; 2347–2964 картки вікон → `dock_cards.h`; 2965– main.
Ризик: багато `static` і forward-declarations (525–537, 1697–1698) — ділити як `.h`, що включаються в один TU (одна одиниця компіляції), а не окремі .cpp.

### 1.4 `SYSui/src/clock_popover.h` (2558, namespace `cpop`, включається в `topbar.cpp:1284`) — P2
26–203 стан+текст/гліфи; 204–393 кнопки, дата, шапка, календар; 394–671 музика MPRIS → `cpop_music.h`;
672–1068 сьогодні, фокус-таймер, живі активності → `cpop_live.h`; 1069–1285 фон+морф; 1286–1608 побудова;
1609–1724 QR → `cpop_qr.h`; 1725–кінець Mg Share → `cpop_mgshare.h`. Ризик низький (той самий TU, namespace зберегти в кожному).

### 1.5 `SYSui/src/cc.cpp` (2492) — P2
Секції `// ====` з назвою в наступному рядку: 1–146 інфраструктура (CmdJob, Throttle); 150–190 стан CC; 191–381; 385–475 сповіщення;
479–586 модулі; 590–864 плеєр; 865–963 збір метрик одним sh; 964–1286; 1287–1346; **1347–1561 NetPage**, **1562–1700 BtPage**,
**1701–1882 SoundPage**, **1883–2085 SysPage**, **2086–2247 NotifPage** → кожна сторінка в `cc_<page>.h`; 2248–2483 збірка/вікно; 2484 main.

### 1.6 `topbar.cpp` (1736) — не ділити; лише якщо зросте: 337–517 «запечений блюр», 747–1022 батареї, 1023–1282 Spotify.

### 1.7 Інсталятори (P2, рідко правляться)
`gui/steps.sh` (2080): 1–239 пакети/hw; 240–… бекап/rollback (`bk*`, `step_rollback` 372–436), далі `step_*` — ділити на
`steps_pkg.sh`, `steps_backup.sh`, `steps_cfg.sh` через `source`. Ризик: `gui/mgos_installer.cpp` викликає `steps.sh <step>` — шлях і `source` відносно `$(dirname "$0")`.

### 1.8 `~/.local/bin/ceo` (2584, Python) — P2
Перетворити на пакет `ceo/` (db.py: схема 192–240, tasks, mem, spawn, cli) зі скриптом-обгорткою. Ризик: воркери кличуть
`/home/doki/.local/bin/ceo` абсолютним шляхом — обгортка має лишитися там же.

## 2. Мотлох, що роздуває пошук (P0)
`~/.config/ignis/{_bak_settings.py,_base.py,_base_dff4faae.py,_base_999637ac.py,_b.py,_b2.py,_d.py,_g.py,_h.py,_m.py,_cp.py}` і їхні копії
в `recovery/configs/ignis/`, плюс `configs/ignis/_bak_clock_popover.h`, `configs/ignis/cc.cpp` (стара копія, справжній — `SYSui/src/cc.cpp`).
≈22 000 рядків дублікатів: grep по `PIXEL_STYLES_WP` чи `def create_` повертає 5 збігів замість 1. Перед видаленням — переконатися,
що жоден скрипт їх не імпортує (`rg "_base|_bak_" ~/.config ~/.local/bin`), і додати `_bak_*`, `_base*` у `.gitignore` sync-скрипта.

## 3. Стиснення документів
- **AGENTS.md (73 рядки, у кожному запиті):** лишити лише «Правила власника» (≤10 рядків) + 3 посилання: `docs/AGENTS_PAIRING.md`
  (уже існує — туди весь блок agy/Claude: власність стилів, правила pixel_waves.h, реєстрація стилю, готові відповіді),
  `MGOS_MAP.md`, `AGENTS_archive.md`. Правила власника зараз дублюються ще й у промпті кожного воркера (ceo) — достатньо одного джерела.
- **MGOS_LOG.md (~45KB):** у живому файлі — заголовок + останні 14 днів / ≤25 записів; старше → `docs/MGOS_LOG_archive_2026-11.md`
  (помісячно, читати лише за потреби через grep). Формат запису ≤5 рядків: `### дата — що [#ID, хто] ✅/🟡/❌` + файли + що не доведено;
  деталі вимірювань — у `ceo task note`, не в журнал. Нагорі — блок «Відкриті 🟡/❌» (5–10 рядків), щоб не читати весь файл.
  Зараз змішані рівні `##`/`###` (з 189 рядка) і порядок не хронологічний (рядок 8 = 12-05 нагорі, далі 12-01…11-28) — уніфікувати.
- **Пам'ять ceo:** SQLite+FTS — ок; рекомендація: у промпт воркера підставляти лише `ceo mem search <теги задачі>` (≤10 фактів), не всю пам'ять.

## 4. Індекс-карта функцій
Згенерований `docs/CODE_INDEX.md` (не руками): для кожного файлу >800 рядків — список секцій і класів з діапазонами рядків,
як таблиці в §1. Джерело: маркери `// =====`, `// ---- «Стиль»`, `^class|^def|^    def create_` (rg -n) або `ctags --fields=+ne`.
Генерувати в `sync_from_system.sh` перед комітом (≈5 с), щоб номери рядків не старішали. Агенти: «спершу CODE_INDEX → Read offset/limit».
Посилання на нього додати в MGOS_MAP.md.

## Не перевірено
- Точні розміри у KB (лише оцінка за рядками).
- Чи копіюють `install.sh`/`sync_from_system.sh` теки цілком, чи списком файлів (критично для §1.1–1.2).
- Чи імпортує щось `_base*`/`_b*.py` у `~/.config/ignis`.
- Назви секцій cc.cpp 191–381, 964–1286, 1287–1346, 2248–2483 (заголовок у наступному рядку після `// ====`).
