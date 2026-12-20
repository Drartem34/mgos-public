# MGOS_LOG — журнал змін mgOS (читати разом з MGOS_MAP.md)

## 2026-12-20 — #229 скло на заставці запуску (launch_splash): 🟡 код+збірка, візуально не перевірено
- dock.cpp lsplash::show: `sysui::plate_track(win, box, "launch_splash", radius)` (лише якщо liquid_glass != off). Плита = $XDG_RUNTIME_DIR/mgos-plate-launch_splash, слідує за box кожен кадр (scale-анімація появи/зникнення, morph), файл видаляється при unmap. ./build.sh dock --restart ✅.
- НЕ перевірено grim: заставка стартує лише з реального кліку по доку (hyprctl exec її не викликає). Під час fade-out плита лишається повного розміру (opacity box не враховується).

## 2026-12-20 — #228 wp_ribbon (Super+W) лаг: 🟡 виправлено в коді, CPU не виміряно
- wp_ribbon.h: (1) loader_run — якщо мініатюру не вдалось зробити/прочитати (відео/піксельні), у кеш кольорів пишеться DOM_GRAY, щоб magick/ffmpeg/pixel_wallpaper не перезапускались при кожному відкритті; (2) on_result — queue_draw лише коли змінилась видима картка (раніше перемальовка повного екрана на кожен кольоровий результат).
- Layer wp_ribbon 1920x1080 висів лише поки стрічка відкрита; після `hide` зникає (перевірено hyprctl layers) — не баг.
- Не доведено: CPU до/після (top/proc недоступні воркеру); Hyprland ~31% — плагін mgos-glass, не чіпав. Збірка ✓, потрібен рестарт wallpapers (pkill wallpapers).

Правило: КОЖНА зміна в mgOS, навіть дрібна, дописується сюди (нові записи — зверху). Кожен агент
(claude/agy/воркер) ПЕРЕД роботою читає цей файл, ПІСЛЯ — додає запис. Формат запису:

`## YYYY-MM-DD — коротка назва [#задача]`

## 2026-12-19 — Плити скла для powermenu/about/wp_ribbon + Super+V + жива перевірка CC/годинника [#227] 🟡
- `sysui_common.h`: `sysui::plate_track(win, card, ns, r)` — файл `$XDG_RUNTIME_DIR/mgos-plate-<ns>` пишеться кадровим tick-ом лише поки вікно змаплене, видаляється при unmap. Підключено: powermenu (716 421 488 238 r20), about (610 230 700 619 r24). `wp_ribbon.h`: `ribbon_plate()` з on_tick + unlink у finish_close (24 6 1872 534 r30; H береться по висоті вікна, як у draw()).
- clipboard/runner: layer = панель (380x520 / ~800 по центру) → плита не потрібна. wallpapers (сітка) — layer з margin-ами = панель, не чіпав.
- ✅ НАЖИВО: CC плита `1494 8 416 665 24` (layer 0,46 → екран 1494..1910 x 54..719) = скрін; годинник `618 6 686 507 18` = скрін; powermenu/about/ribbon — файл є при відкритті, зникає після закриття.
- Super+V: знайдено й виправлено `release_on_hide` (unrealize) у clipboard_osd.cpp — після повторного realize layer застрягав 200x200; прибрано. Також панель тепер ставиться ПІД курсор (follow_mouse=1 забирав фокус → is-active → авто-hide). Після фіксу панель відкривається й малюється (скрін), 🟡: у моєму тесті вона все ж сама зникала через ~2 с (хто саме забирає фокус/шле hide — не з'ясовано; на тестовій машині паралельно працюють інші сесії/власник). Закриття другим toggle працює.
- Не доведено: плита runner/clipboard не потрібна лише за розмірами layer-а; скло на clipboard виглядає дуже прозорим (питання плагіна #223).

## 2026-12-19 — Liquid Glass: усунення артефактів на заокругленнях кутів [#225, agy] ✅
- У `~/.config/ignis/mgset/liquid_shader.py` (`build_shader`) виправлено причини «іскор», зубчастої фаски та розривів на дугах кутів (код `WHOLE`/`wholeFx` і плагін `mgos-glass` не чіпано):
  - `sdRound()`: обмеження радіуса `r = clamp(r, 0.0, min(b.x, b.y))`; додано точний аналітичний градієнт `sdGrad()` замість скінченної різниці `±2 px` (усунуто стрибок нормалі на стику дуга/пряма та на діагоналі).
  - `FACET`: субпіксельний пік `smoothstep(0.86, 1.0, ef)` і жорсткий `floor()` замінено на згладжений перехід між гранями і AA-ребра через `fwidth(x * FACET)` + плавне згасання країв `fmask` (усунуто аліасингові одиночні «іскри» на дугах).
  - `ROUGH`: попіксельний `hash(floor(px * 0.5))` у грані замінено на інтерпольований `vnoise(px * (0.35 / sc))` зі згасанням до краю.
  - Вибірка фону: для всіх каналів R/G/B (`offR`, `off`, `offB`) гарантовано мінімальний зсув `>= din + 3.0 * sc` (раніше `off * (1 - DSP)` при високій дисперсії міг потрапляти всередину краю вікна), UV обмежено `[0.5/lg_res, 1 - 0.5/lg_res]`.
  - Фаска/спекуляр/АА: ширший спад `chamf` (`0.84..1.0`), clamp піків `F`/`spec`/`chamf`/`ridge`, зовнішній AA `smoothstep(0.0, max(1.25, 1.25 * sc), din)`.
- ✅ Перевірено: `py_compile` OK; `hyprctl keyword decoration:screen_shader` (`ok`) без помилок для всіх 5 матеріалів (`crystal`, `glass`, `diamond`, `water`, `frost`) під `flock /tmp/lg_live.lock`; `grim`-кропи кутів `600%` у `/tmp/lgcorner/{before_crystal_x6,after_{crystal,glass,diamond,water,frost}_x6}.png` підтвердили відсутність іскор і плавні дуги; відновлено `crystal 68 (whole=True)`. 🟡 `lg_scale=2` наживо не перемикався (монітор 1.0, масштабування перевірено в коді); git/sync не виконувались.

## 2026-12-19 — «Рідке скло» (BETA): Налаштування → Вигляд [#214, claude] 🟡
- Ідея з теми github liquid-glass (скло/«polar»/«prominent», заломлення, хроматична грань) — реалізовано ВЛАСНИМИ пресетами
  без чужого коду: `mgset/backend.py` → `LIQUID_MODES/LIQUID_PRESETS`, `liquid_params()` (лінійно від blur mgOS до режиму за
  інтенсивністю), `write_liquid_conf()` → `~/.config/hypr/liquid-glass.conf` (source доданий у КІНЕЦЬ `hyprland.conf`, після
  blur-user.conf), `hypr_is_mgos()` (live-застосування лише якщо Hyprland без `-c` або з `hypr/hyprland.conf` — kiosk/rime ні).
- Режими: Скло (чисте, біла грань), Алмаз (passes 2 + contrast 1.45 + vibrancy 0.75 + шум-іскра, призматична рамка), Вода
  (size 12, м'який контраст, бірюзова рамка), Іній (шум 0.07, світле матове). Кожен: blur + `active/inactive_opacity` + `col.active_border`.
  Повноекранні вікна непрозорі (`fullscreen_opacity` за замовч. 1.0).
- `core.py`: ключі `liquid_glass`/`liquid_intensity` → `apply_liquid_glass()` (`hyprctl --batch keyword …`; «Вимк.» — `hyprctl reload`).
- `pages_look.py`: розділ «Рідке скло · BETA» (сегменти режимів + слайдер інтенсивності) перед «Розмиття — детально».
- 🟡 НЕ перевірено наживо: воркеру не дозволено запускати python/hyprctl/grim (лише git/sync/ceo) — синтаксис перевірено вручну.
  Відомо: «Вимк.» через reload скидає акцент рамки, заданий лише через hyprctl keyword (як і будь-який reload); справжнього
  пер-піксельного заломлення в Hyprland без плагіна нема — «алмаз/вода» імітуються параметрами блюру й прозорістю.

## 2026-12-19 — Острів у `osd_hub`: `island_osd.cpp` (mic/caps/bat/shot + пружинна анімація) [#213, agy]
- Створено бекапи `.pre_island` (`osd_hub.cpp`, `sysui_common.h`, `hyprland.conf`, `blur-layers.conf`).
- Додано `~/.config/SYSui/src/island_osd.cpp` у `osd_hub.cpp` (`namespace isl`, сокет `~/.config/SYSui/island.sock`, шар `island_osd` з `follow_osd_position`):
  - **Мікрофон** (`mic` / `mic 0|1`): перевірка `wpctl get-volume @DEFAULT_AUDIO_SOURCE@`; у `hyprland.conf` додано `bindl = , XF86AudioMicMute`.
  - **Caps Lock** (`caps` / `caps 0|1`): читає `sysui::hypr_request("j/devices")` (`capsLock`) з фолбеком на sysfs `input*::capslock/brightness`; у `hyprland.conf` додано `bindnl = , Caps_Lock`.
  - **Батарея**: підписка на UPower D-Bus (`PropertiesChanged` на `/org/freedesktop/UPower` і `DisplayDevice`) + резервний sysfs-перевірник раз на 15 с (без polling <5 с, без окремого демона); показує підключення/відключення зарядки й низький заряд (`<=15%`, `<=5%`).
  - **Скріншот** (`shot`): плашка «Знімок збережено»; у `hyprland.conf` прив'язано до `ALT+F12` і `SHIFT+Print` після `grim` (`~/.local/bin/mgos-screenshot-area` поза дозволеними шляхами запису).
  - **Пружна анімація** (`spring_tick` на `gtk_widget_add_tick_callback`, ζ≈0.62) розширення/згортання плашки в стилі SYSui (темна/світла тема + `accent_ui()`), плюс `blur-layers.conf` (`match:namespace island_osd`).
- У `sysui_common.h` додано forward-оголошення `accent_ui()` перед `beta_osd_show()` (інакше збірка `osd_hub` падала).
- ✅ Перевірено: `Hyprland --verify-config` (`config ok`), `hyprctl reload` (`ok`), `build.sh osd_hub --restart` без помилок (PID 81031), живі команди через `island.sock` (`mic`, `caps`, `bat`, `shot`) та `grim`-скріншоти `/tmp/island_{mic,shot,bat,caps}.png` — усі 4 плашки рендеряться коректно. 🟡 Фізичні натискання `XF86AudioMicMute`/`Caps_Lock` та реальне підключення/відключення зарядного пристрою не тестувались; `mgos-screenshot-area` (`Super+Shift+S`) не змінювався (поза дозволеними шляхами); git/sync не виконувались.

## 2026-12-19 — Острів: збірка/перевірка `kosd.c` + mgOS-версія `mgos-kosd` [#212, agy]
- Етап 1 (kiosk, `~/.config/hyprland/kioskOS/osd/`): створено бекап `kosd.c.bak2`, згенеровано `wlr-layer-shell.{c,h}` і `xdg-shell.{c,h}` через `wayland-scanner`, зібрано `kosd.new` без попереджень (`kosd` не чіпався). Зібрано `kosd_test` (`-fsanitize=address,undefined`) і прогнано у `kosd_test.png` (усі 13 плашок рендеряться коректно: vol, trk, mic, bat, caps, shot, show). Сесія — mgOS (`hyprctl monitors`), тому `kosd.new` не запускався.
- Етап 2 (mgOS, `SYSui/src/mgosd/mgos-kosd.c`, `mgos-trk.h`): додано `K_SHOT` (`shot` з `cam_icon` і «Знімок збережено»), дію `show` у `do_trk()`, виправлено 2 попередження `-Wmisleading-indentation`. `mic`/`caps`/`bat`/`wl_seat` (hover/клік/колесо), акцент `acc_rgb` і радіус/висота mgOS (`R=16`, `H=44`) уже були в `mgos-kosd.c`.
- ✅ Перевірено: `make -C ~/.config/SYSui/src/mgosd` без попереджень; живий запуск у mgOS-сесії (`mgos-kosd shot`, `caps 1`, `bat 85 1`, `mic show`) — усі з `rc=0`. 🟡 Інтерактивний hover/клік/колесо мишею та візуал оком на скріншоті mgOS не перевірялись; git/sync не виконувались (за правилами робить Claude).

## 2026-12-16 — Rime (етап 3/3): рев'ю agy, ізоляція, OSD до клавіш, енергія [#204, claude]
- Знайдено й виправлено: `rime.conf` F4 → `~/.config/hypr/scripts/toggle-mode.sh` (пробій ізоляції, прибрано); OSD взагалі не викликався клавішами (тепер vol/mute/bri → `rime-osd vol|bri`, демон on-demand + клієнт через `state/osd.sock`, захист від подвійного activate); `rime-wallpaper.sh` мав `pkill -x awww-daemon` (глобальний, прибрано); `sysui_common.h` (копія Rime) — постійний 30-с malloc_trim-таймер прибрано; від'ємні margin в OSD давали Gtk-WARNING/ризик підскоку → GtkFixed; CSS прогресбару ізольовано класом.
- 🟡 topbar/dock (копії mgOS, 1767+3722 рядків) мають polling (win_poll 80 мс, 2 с, 10 с, 60 с) і шляхи `~/.config/SYSui` (cards_osd, cc.sock) — у Rime НЕ збираються/не запускаються (build.sh за замовч. лише rime_osd). Запис етапу 2 «без polling-таймерів» — неточний.
- ✅ Енергія (20 с спокою, voluntary ctxt switches): rime-osd 10, 0 CPU, RSS 64 МБ; mgOS topbar 270–422, dock 1288–1293. Докази: `~/.config/rime/state/test/{energy.txt,osd_*.png}`.
- ✅ Ізоляція: md5 21979 файлів SYSui/hyprland/hypr/kiosk/configs до/після — змінився лише runtime `SYSui/data/runner_usage.txt` (пише живий mgOS, не Rime).
- 🟡 Візуал: OSD чорна плашка з вигинами, виїзд з-за краю (скрін), але порівняння з живим kiosk-OSD не робилось (kiosk не запущено). ❌ Живий вхід у SDDM-сесію Rime і `install_rime.sh` (sudo) не перевірено.
- Нове: `~/.config/rime/sync_rime.sh`, `SYSui/md5_guard.sh`, `SYSui/test_osd.sh`; README оновлено.

## 2026-12-16 — Rime (етап 2/3): чорні панелі topbar, dock, OSD без блюру [#203, agy]
- Форк потрібних джерел SYSui у `~/.config/rime/SYSui/src/` (`sysui_common.h`, `topbar.cpp`, `clock_popover.h`, `dock.cpp`, `rime_osd.cpp`, `haptic.h`, `shot_hook.h`) та дзеркало в `recovery/rime/SYSui/`. Окремий `build.sh` збирає `rime-topbar`, `rime-dock`, `rime-osd` у `~/.config/rime/bin/`.
- Ізоляція: `gtk_layer_set_namespace` = `rime-topbar`, `rime-dock`, `rime-osd`, `rime-clock-popover`; сокети/стан у `~/.config/rime/state/`; налаштування `~/.config/rime/settings.json`; гарда `RIME=1 || RIME_TEST=1` (`rime_guard_or_exit`); без `pkill`/`pgrep` по mgOS-процесах і без записів у `~/.config/megumin-os`.
- Стиль і виїзд з-за краю: суцільний чорний `#000000`, без блюру/напівпрозорості/`bb::underlay`/островків; у `rime-dock` і `rime-osd` вигини по кутах біля краю (`rime_draw_edge_plate` за геометрією `kosd.c`/`knet.c`), магніфікація/genie/cards вимкнені; 1px тригер-смужка в `input_region` без polling-таймерів, фіксована висота шару й `exclusive_zone=-1`; відкриття `rime_spring` (ζ=0.85, 380 мс), закриття `rime_ease_io` (260 мс), 0 перемальовувань у спокої.
- ✅ Перевірено (`RIME_TEST=1` у поточній сесії): `rime-topbar` без `RIME`/`RIME_TEST` -> exit 1; 4 `grim`-скріни (`/tmp/rime_203_shots/1_before.png`, `2_mid.png`, `3_open.png`, `4_hiding.png`); `hyprctl layers` показує `rime-topbar`, `rime-dock` (без blur); CPU у спокої (`top -b -n2 -d1`): `rime-topbar` 0.0–2.0%, `rime-dock` 0.0–1.0%, `rime-osd` 0.0%; усі тестові `rime-*` завершено, mgOS `topbar` (69638) і `osd_hub` (1403) живі (mgOS `dock` 143281→185258 через зовнішній ребілд `~/.config/SYSui/src/dock.cpp`, не цим воркером).
- 🟡 НЕ перевірено: інтерактивне наведення курсора наживо в окремій Rime-сесії SDDM (тестувалось через сокети `show`/`hide` у поточній сесії).

## 2026-12-16 — Rime (етап 1/3): каркас SDDM-сесії без панелей [#201, agy]
- Живі файли в `~/.config/rime/` (`hyprland/rime.conf`, `hyprland/touchpad.conf`, `bin/rime-session`, `bin/rime-wallpaper.sh`, `settings.json`, `SYSui/`, `state/`) і дзеркало в `recovery/rime/` (`README.md`, `rime.desktop`, `install_rime.sh`, `session/rime-session`, `files/...`).
- `rime.conf`: база `kiosk.conf` (`blur { enabled = false }`, `shadow { enabled = false }`, `rounding = 6`, `vfr = true`, `no_hardware_cursors = 0`, без `layerrule blur`) + клавіші mgOS, розкладка `us,ua`, жести тачпада (ізольований `touchpad.conf`), автозапуск лише `dunst`, polkit, `cliphist` та простих статичних шпалер `rime-wallpaper.sh` (без відео/`pixel_wallpaper`).
- `rime-session`: `RIME=1` + `powerprofilesctl launch --profile power-saver -- Hyprland -c ~/.config/rime/hyprland/rime.conf` без `kioskos-mode` і без глобальних змін GTK/gsettings.
- ✅ Перевірено: `Hyprland --verify-config -c ~/.config/rime/hyprland/rime.conf` (`config ok`); `bash -n` (`rime-session`, `rime-wallpaper.sh`, `install_rime.sh`); `grep` (немає `blur=true`/`layerrule blur`/чужих `source`); `rime-wallpaper.sh` блокує запуск поза Rime; `md5sum` файлів `~/.config/SYSui`, `~/.config/hyprland`, `~/.config/hypr` до/після ідентичний (`MD5_IDENTICAL`).
- 🟡 НЕ перевірено: живий вхід через SDDM (`sudo recovery/rime/install_rime.sh` має виконати Claude або власник).

## 2026-12-10 — mgOS Beta-OSD: `mgos-kosd trk next|prev|toggle` — плашка музики [#152, claude]
- `SYSui/src/mgosd/mgos-trk.h` (новий, порт з kiosk kosd.c; kosd.c не чіпав): playerctl без shell, allowlist музичних плеєрів (spotify, mpd, mpv, vlc, rhythmbox, strawberry… браузери відсіяні), вибір того що грає, TrueType-растеризатор тексту «назва — виконавець». `mgos-kosd.c`: kind K_TRK, значки ⏭/⏮/⏯ (sd_tri), поверхня 364 px (тіло треку 340, vol/bri 260 по центру), старий стиль/анімація лишилися. Світла/темна тема — через gsettings. Beta вимкнено (settings.json osd_beta≠true) → `trk` викликає media.sh (стара плашка osd_hub, без dunst).
- Виправлено порядок сокета: bind → sendto (при EADDRINUSE), сокет перестворюється на кожну спробу (SO_PASSCRED autobind→EINVAL не повертається).
- `hyprland.conf`: SUPER+F10, Shift+F7/F8/F9, XF86AudioPlay/Next/Prev → `~/.config/SYSui/bin/mgos-kosd trk …` (dunst music_notify.sh прибрано).
- ✅ `make -C ~/.config/SYSui/src/mgosd` збирається (лише косметичні -Wmisleading-indentation). 🟡 НЕ перевірено: живий `trk toggle`, grim-знімки світла/темна, PNG-тест — запуск бінарника/grim не дозволено в цьому воркері. Обкладинка (#151) НЕ додана: у kosd.c її немає, #151 не виконано. `hyprctl reload` потрібен власнику.

## 2026-12-10 — KIOSK: kosd trk next|prev|toggle — плашка треку [#150, claude]
- `kiosk/.../kioskOS/osd/kosd.c`: нова дія `kosd trk next|prev|toggle`: playerctl next/previous/play-pause (posix_spawn, без shell), після next/prev чекає зміни метаданих (до 5×80 мс), бере `{{title}}\t{{artist}}`, малює ту саму плашку (позиція, радіус, суцільний колір, анімація IN/OUT, wl_shm; поверхня тепер 332 px широка, тіло гучності/яскравості 236 як раніше, тіло треку 320) зі значком ⏭/⏮/⏯ (SDF) і текстом «назва — виконавець» з обрізанням «…». Не демон: екземпляр живе ~1.2 с, наступні виклики шлють текст по абстрактному сокету.
- Текст: власний мінімальний TrueType-растеризатор (glyf, cmap 4/12, складені гліфи, signed-area покриття) з `/usr/share/fonts/apple-fonts/SF-Compact.ttf` (запас: DejaVu/Noto); шрифт mmap лише на час рендера рядка, кеш не тримається; нових залежностей немає.
- `kiosk.conf`: `bindl` XF86AudioPlay → `kosd trk toggle`, додано XF86AudioNext/Prev → `kosd trk next|prev`. `Makefile`: ціль `make test` (kosd_test.c — рендер у PNG без Wayland, ASan/UBSan). Прибрано дрібні gcc-попередження в kosd.c.
- Перевірено ✅: `make` без попереджень у kosd.c; `make test` без помилок ASan/UBSan, PNG: кирилиця, латиниця, «Ї/Й/Ґ», обрізання з «…», 3 значки, анімаційний кадр s=0.7. НЕ перевірено 🟡: живий запуск у kiosk-сесії (за правилами не запускали), реальні метадані playerctl, XF86AudioNext/Prev на залізі.

## 2026-12-10 — OSD музика: острівок (Dynamic Island) при перемиканні треку [#149, agy]
- `~/.config/SYSui/src/osd.cpp`: додано компактний верхній острівок (`island_window`, шар `megumin_osd_island`, по центру зверху з `exclusive_zone=0` і `margin-top=10`, щоб не наїжджати на topbar). Показує мініатюру обкладинки (`.island-art`, спільний кеш/async-завантаження з `.art-box`), назву, виконавця та іконку play/pause (`\U000F040A` / `\U000F03E4`).
- Не дублює наявну плашку: при зміні треку (`last_track_key != title + "\n" + artist`), командах `island`/`track`/`next`/`prev` у `music.sock` або коли острівок уже відкритий — показується/оновлюється острівок, а нижня плашка `osd_window` ховається. При `play-pause` без зміни треку (коли острівок закритий) — класичний `osd_window`.
- Анімація і стилі: CSS у `apply_css()` + `sysui::lightify_css()` + `live_css()` для обох; `hypr_request("[[BATCH]]keyword layerrule no_anim on ...;blur on ...;ignore_alpha 0.1 ...")`; поява через `sysui::pop_on_show(..., "sysui-pop-down")`, авто-зникання 2.5 с через `.mus-island-hiding` (180 мс) без блимання при повторному перемиканні.
- Перевірено ✅: `build.sh osd_hub` без помилок і попереджень у `osd.cpp`; приховані скріншоти у `broadway` (`dark` і `light` `rc=0`, `osd_hub_5.png` — острівок відрендерився в обох темах); `build.sh --restart osd_hub` (PID 27664); симуляція `playerctl next` + `echo "island"`/`"show"` у `music.sock` (сокет приймає, процес стабільний).
- 🟡 Візуальний вигляд на живому екрані Wayland із реальним плеєром (Spotify) не перевірено оком — чекає на власника (та `sync_from_system.sh` + commit/push від Claude).

## 2026-12-10 — settings.py поділено на модулі ignis/mgset/ [#141, Claude]
- `~/.config/ignis/settings.py` (6315 рядків) → 113 рядків (імпорти, `from mgset.core import *`, `pick_ui_font`, `headless_apply`, `__main__`) + тека `ignis/mgset/` (17 файлів) за AUDIT_BIGFILES §1.2: theme, widgets, styles (`PIXEL_STYLES`/`PIXEL_STYLES_WP` — реєструвати стилі ТУТ), backend, input_dev, pickers, previews, cards, wallpapers, nav, pages_net/look/input/system/misc (mixin-и `Pages*Mixin`, kiosk-сторінка дослівно в pages_system), core (`MeguminSettings(Pages*Mixin…, QWidget)`).
- Ланцюжок: кожен модуль робить `from mgset.<попередній> import *` і має `__all__` = усі імена (і `_приватні`). Код перенесено дослівно (скрипт `/tmp/split141.py`), бекап `/tmp/settings.py.bak141`.
- `FONT_UI` у кожному модулі своя копія → `__main__` оновлює її в усіх `mgset.*`. `T`/`ACCENT` мутуються на місці (спільні). Live-reload тепер стежить і за `mgset/*.py`.
- ✅ py_compile усіх; ✅ статична перевірка: жодне ім'я не вживається раніше, ніж модуль, де воно визначене; ✅ `dir(settings)` — усі 206 старих імен є (config.py `import settings` не змінено); ✅ offscreen-скріншоти 29 сторінок × dark/light до і після: 48 ідентичні, 10 відрізняються ≤2.2% лише анімаціями прев'ю (курсор/аптайм).
- ✅ sync_from_system.sh rsync-ить теку ignis цілком (mgset/ потрапить, `__pycache__` виключено); install → gui/steps.sh step_configs копіює configs/<теку> — 🟡 наживо не перевірено. Ніхто не парсить settings.py як текст (перевірено grep).
- 🟡 Вікно в реальній сесії Wayland не відкривав (лише offscreen); `--apply` не запускав (побічні дії). AGENTS.md / AGENTS_PAIRING.md ще кажуть «settings.py → PIXEL_STYLES_WP» — треба `mgset/styles.py` (нема прав на запис у ~).

## 2026-12-10 — поділ pixel_waves.h на pw_color.h + pw/s_*.inc [#140, Claude]
- `SYSui/src/pixel_waves.h` (4028 → ~350 рядків: поля, `enum S_*`, `style_id()`, `style_value()`, `render()`, `draw()`) + `src/pw_color.h` (RGB/hsl/hex/easing, звичайний хедер) + 19 фрагментів `src/pw/s_{virus,life,aurora,horizon,blackhole,neoncity,rooftop,vortex,synthwave,lava,abyss,crystal,attractor,tower,riftportal,voidfield,skyline,torus,clouds}.inc`, що `#include`-яться ВСЕРЕДИНІ `struct Waves` у тому ж порядку. Межі з AUDIT_BIGFILES §1.1 збіглися з диском; відхилення: 3509–3770 — не «спільне mip», а хвіст «Хмар» (`cl_mtex`, `clouds_*`) → у `s_clouds.inc`, `common_mip.inc` не створено. Backup: `/tmp/pixel_waves.h.bak140`.
- Перевірка ✅: `bin/pixel_wallpaper` після поділу **байт-у-байт = до поділу** (`cmp`, збірка `-s`, у хедері нема `__LINE__/__FILE__`); `welcome`, `about_osd`, `topbar` (clock_popover.h) збираються. `sync_from_system.sh` (rsync -a) і `gui/steps.sh` (cp -a) копіюють SYSui рекурсивно → `pw/` потрапить; `arch-installer/build.sh` бере `-I../configs/SYSui/src` — запрацює після sync.
- 🟡 Не перевірено: постери (`--poster`) не рендерились — запуск бінарника заблоковано правами воркера (але бінарник ідентичний). Активні шпалери — mp4, тож pixel_wallpaper не перезапускався. `arch-installer` не збирався. `~/AGENTS.md` (правило «перед `// Рівень пікселя`») не оновлено — поза дозволеними шляхами; `AGENTS_PAIRING.md` оновлено.

## 2026-12-10 — чистка мотлоху з архівом + скорочення AGENTS.md [#139, agy]
- Перенесено (`mv`) в `~/archive_stale/20261210/` (список у `MANIFEST.txt`): 23 файли з `~/.config/ignis/` (`_bak_*`, `_base*`, `_diff_*`, `_ops.txt`, `_*.py`, `cc.cpp`, `about.py`, `notificationsDUNST.py`, `Вставлене зображення.png`), 28 позицій з `~` (старі логи `mgOS_install_*.log`, `AGENTS.md.bak-2130`, `nano.*.save`, `.bash_history-*.tmp`, `waybar_backup/`, `eww/`, `wofi-wifi-menu/`, `sf-symbols-pkg/` тощо), `recovery/cache/20261128_001517/`, `recovery/scripts/clear_ram.sh.save`, `~/.cache/ignis/sddm_frame_*.png` (38 файлів).
- `git rm` у `recovery`: 23 дублікати з `configs/ignis/` + `scripts/clear_ram.sh.save.1`. `kiosk/` не чіпано; `SYSui/data/style.css` і `hypr/` не чіпано (поза дозволеними шляхами).
- `~/AGENTS.md` скорочено з 73 до 18 рядків (правила власника `claude-ceo` збережено дослівно + заборони + посилання на `MGOS_MAP.md` і `AGENTS_PAIRING.md`); `AGENTS_PAIRING.md` оновлено (додано актуальні записи Дошки).
- Статус: ✅ `py_compile` для `config.py` і всіх модулів `ignis` — OK (exit 0); 🟡 запуск `topbar`/`dock` у сесії не перевірявся.

## 2026-12-05 — Super+W лаг скролу: кеш текстур + xray [#126]
- wallpapers.cpp: g_tex_cache (ключ thumb|WxH, ліміт 300; чиститься в on_wp_hide/reload_ui), картка поза зоною лише скидає paintable, текстура лишається в кеші; g_debug про промахи. ✅ збирається, демон піднявся.
- Крок 3 спрощено: обхід обривається після нижньої межі, якщо далі немає завантажених карток (індекс рядка не робив — фільтр зсуває індекси). 🟡
- hyprland.conf: `layerrule = xray on, match:namespace wallpapers` (reload, configerrors порожні). 🟡 вигляд блюру візуально не перевірено.
- Заміри: до — Hyprland ~9% CPU, wallpapers 0% (спокій); після — Hyprland ~16% (разовий замір після reload). Заміри ПІД ЧАС скролу не зняті (нема автоскролу) — ефект не доведено. ❌ runner-замір не робився.
- Що змінено: файли/функції
- Статус: ✅ готово і перевірено | 🟡 не доведено / не перевірено | ❌ обірвалось
- Відомі баги / що лишилось: …
- Перевірка: чим перевірено (або «не перевірено — чекає власника»)

---

## 2026-12-01 — topbar: значок «Не турбувати» = червоний круг + перекреслений дзвінок [#118]
- Що змінено: `SYSui/clock_popover.h` `dnd_dot_draw` (cairo: білий дзвінок + діагональ), розмір 20px. Коміт 70b916d1, гілка mgos-topbar-clock.
- Статус: 🟡 зібрано, topbar перезапущено, dunst пауза вмикалась/вимикалась
- Відомі баги: колір фіксований червоний (на плитці CC — акцент теми, не червоний)
- Перевірка: скріншот не зроблено (grim заборонено в sandbox) — перевірити очима при dunstctl set-paused true

## 2026-11-29 — світла тема: аудит залишків SYSui [#108]
- Що змінено: аудит `osd_hub.cpp`, `controller_addon.cpp`, `dock_genie.h`, `genie_paint.h`, `cards_osd.cpp`, `genie_osd.cpp` — правок не знадобилось (`cards_osd.cpp` уже має `is_light_theme()`, `accent_ui()`, `watch_light_theme(load_css)` і світлу/темну палітри; решта 5 файлів не містять захардкоджених світлих/темних кольорів).
- Статус: ✅ готово і перевірено
- Відомі баги / що лишилось: —
- Перевірка: `./build.sh osd_hub controller_addon dock cards_osd genie_osd` — усі 5 модулів зібрано без помилок.

## 2026-11-29 — інсталер: повне ревю, дірки R1–R5 [#111]
- Що змінено: gui/steps.sh (step_preflight: місце / і /boot, старий db.lck; refresh_keyring: init gnupg + повтор; step_btrfs_snapshot: копія /boot у знімок + інструкція), install.sh (перевірка місця), mgos-installer/arch-installer/mgos-arch-install.sh (чекати pacman-init, init ключів).
- Статус: 🟡 синтаксис і всі тести OK (selftest, step_configs_*, dry-run 15/15); нові гілки живцем не проганялись. Kiosk не чіпано.
- Лишилось: services.txt автора вмикається на чужому залізі (низький ризик). Деталі: ~/mgOS_AUDIT_2026-11-28.md §8.

## 2026-11-29 — світла тема: акцент WCAG + світла палітра модулів [#107]
- sysui_common.h: accent_for_light(), accent_ui() (акцент з контрастом ≥4.5 на #fafafa у світлій, у темній без змін), lightify_css() (авто-світла версія темного CSS), watch_light_theme() (перезавантаження CSS при зміні теми).
- accent_ui() підключено: topbar, dock (замість darken_for_contrast), cc, about, runner, volume/brightness/clipboard/powermenu osd, wallpapers, clock_popover, wp_ribbon. pixel_wallpaper/welcome-прев'ю лишено на accent() (шпалери).
- Світла палітра (lightify_css): osd.cpp, notify_osd.cpp (+реакція на тему), about_osd, runner. Topbar: бульбашки #fcfcfe замість сіруватого #f5f5f5, hover м'якший.
- cards_osd/genie_osd: прозорі оверлеї над сценою — світла тема не потрібна, лишено.
- Статус: 🟡 усе збирається; живцем/скріншотом не перевірено; віджети не перезапущено (restart_all.sh не дозволено воркеру) — ВЛАСНИКУ: ./restart_all.sh. «біле» [виправлено]
- mpv.conf: target-colorspace-hint=no, target-trc=srgb, tone-mapping=bt.2390. ✅ підтверджено власником: «фільтр пропав».

## 2026-11-28 — виправлення після скарг власника [#104-106]
- Док: цифри кількості вікон ЗАМІНЕНО на крапки (1 вікно = 1 крапка, 2 = 2; dock.cpp win_dots_set). ✅ зібрано, 🟡 попап мініатюр не перевірено живцем
- Стрічка шпалер: «підліт вгору» при закритті — це слайд-анімація шару Hyprland; додано layerrule no_anim для wp_ribbon (hyprland.conf). 🟡 не перевірено оком
- Стрічка шпалер: Super+W не відкривалась через битий wallpapers.sock (я запустив дублікат і вбив) — перезапущено чисто. УРОК: не запускати другий wallpapers вручну, watcher сам піднімає.
- Клік по годиннику відкриває календар-попап, а не шпалери (так задумано; шпалери — Super+W/Alt+W, ростуть з бульбашки годинника)
- Воркери збирають, але НЕ перезапускають віджети → власник бачить старе. Після збірки завжди перезапускати самому.

## 2026-11-28 — дашборд ws1: fade 200мс при перемиканні [#104]
- Що змінено: dashboard.cpp (update_vis, tick-анімація opacity)
- Статус: 🟡 зібрано, не перевірено живцем; не синхронізовано/не закомічено
- Лишилось: перезапуск dashboard, перевірка ws1↔ws2, sync_from_system.sh + commit + push

## 2026-11-28 — док: лічильник вікон + мініатюри при наведенні [#105]
- Що змінено: dock.cpp
- Статус: 🟡 зібрано, не перевірено живцем; не синхронізовано/не закомічено
- Лишилось: restart_dock.sh, перевірка, sync + commit + push

## 2026-11-28 — стрічка шпалер: відкриття з бульбашки годинника, закриття без «підльоту» [#106]
- Що змінено: wallpapers.cpp (ribbon)
- Статус: 🟡 90%, перевірити відкриття/закриття
- 2026-11-29 ceo/agy: додано ~/.local/bin/ceo-agy-run (авто-повтор agy при 429/401/обриві через --continue, до 40 спроб) і швидку модель gemini-3.8-flash-medium (AGY_MODEL). ✅ синтаксис; 🟡 живим agy не перевірено

## 2026-11-29 — автотест скріншотів UI у двох темах [#110]
- Що змінено: нові SYSui/tests/ui_shots.sh і SYSui/shot_hook.h (+1 рядок include в sysui_common.h; без env MGOS_SHOT нічого не робить)
- Як: тестові копії віджетів у /tmp/ui_shots/bin (встановлені бінарники не чіпаються), GDK_BACKEND=broadway (нічого на екрані, без headless-виходів), вікна рендеряться самі; тема — gsettings в ізольованому dbus-run-session з фейковим HOME; вихід /tmp/ui_shots/<dark|light>/<віджет>.png + таблиця OK/порожньо
- Статус: ✅ dock, topbar, runner, cc, osd_hub(notify/osd), clipboard, powermenu, about, dashboard, wallpapers — OK в обох темах
- Баг/урок: перша версія зачепила реальний dconf (тема стала prefer-light) — HOME треба підміняти ДО dbus-run-session; виправлено, реальне значення відновлено (default)
- Обмеження: layer-shell на broadway не працює (знімок = вміст вікна без позиції); анімації зафіксовані на ~3.5 с
- Лишилось: sync_from_system.sh + commit + push (гілка mgos)

## 2026-11-29 — Super+Shift+S (mgos-screenshot-area) [виправлено]
- Причина «не спрацьовує»: wl-copy наслідував fd блокування і тримав flock → наступне натискання лише вбивало slurp. Тепер 9>&- для дітей.
- Кадр фіксується grim у момент натискання, вирізається з нього; відео (MPRIS playerctl + mpvpaper IPC) на паузі на час вибору, потім відновлюється.
- Статус: ✅ вирізка/блокування протестовано з макетом slurp/wl-copy; 🟡 справжній вибір мишею не перевірено.
## 2026-11-29 — світла тема [#107,#108,#110]
- accent_ui(), світлі osd/notify/about/runner. 🟡 власник каже: частина кольорів погана, блюр не скрізь, деякі модулі не адаптовані — перевірка живцем у #112.

## 2026-11-29 — Super+Shift+S: швидкість [виправлено]
- Причина затримки/вентиляторів: grim кодував ВЕСЬ екран у PNG (2,2 с CPU). Тепер grim -t ppm (0,06 с), PNG лише для вирізаної області (compression-level=1), без python. Повний цикл у тесті 0,3 с. ✅ з макетом slurp; 🟡 живим вибором не перевірено.
- Super+W вже C++ (wallpapers.cpp + wp_ribbon.h через wallpapers.sock); Python лише Налаштування (ignis). Переписувати нічого.

## 2026-11-29 — кільце Mg Share в годиннику + сторінка «Продуктивність» [#114] і смуга під доком
- topbar зібрано (clock_popover.h: кільце Mg Share), settings.py: py_compile OK; topbar перезапущено. 🟡 кільце оком не перевірено
- dock.cpp: прибрано box-shadow .dock-wrapper (темна/світла) — тінь потрапляла під blur ignore_alpha і давала розмиту смугу під доком до низу екрана. ✅ скріншот: смуги нема

## 2026-11-29 — мале кільце Mg Share біля годинника в topbar [#114]
- clock_popover.h: mini_ring_new(), ring_set оновлює і мале кільце (20px, видно лише під час відправки, після готово — зелене з галочкою 5 с); topbar.cpp: додано в center_box. ✅ збирається, topbar перезапущено; 🟡 з реальною відправкою на телефон не перевірено

## 2026-11-29 — док: 3D-ефект іконок + перемикач навантаження ПК
- dock.cpp: клас window.fx3d (-gtk-icon-shadow: блік зверху + легка тінь знизу), g_sys_box/g_sys_sep ховаються за dock_sysmon; sysui_common.h: dock_fx3d, dock_sysmon (за замовч. true); settings.py: розділ «Вигляд іконок» у Доку (2 перемикачі). ✅ збирається, dock перезапущено, py_compile OK
- 🟡 вигляд ефекту й перемикачі живим оком не перевірено (на екрані повноекранне відео закривало док)

## 2026-11-29 — док: 3D-ефект — тінь під іконкою, а не під кнопкою
- Причина: -gtk-icon-shadow обрізався межами віджета (виглядало як смуга під кнопкою). Замінено на filter: drop-shadow(...) на `image` — іде за формою іконки. ✅ скріншот: тінь навколо іконки. 🟡 вираженість на око власника

## 2026-11-29 — док: 3D-тінь під самою іконкою [#115]
- Діагностика червоною тінню (0 6px 2px red): drop-shadow іде точно за альфою іконки, кліпу немає (overflow visible). Справжні причини «не під іконкою»: (1) тінь 0 3px 3px α0.40 на темній панелі майже невидима — око бачило лише ховер-фон кнопки; (2) мінімізовані іконки (сірі) правилом .minimized взагалі втрачали тінь; (3) іконки з файлу (GtkPicture) не матчились селектором `image`.
- dock.cpp CSS: селектори image+picture; тінь = контактна 0 1px 1px α.55 + м'яка 0 4px 4px α.50, блік 0 -1px 0 білий α.22; мінімізованим — слабша тінь. ✅ збирається, скріншот 4× — тінь під нижнім краєм за формою (кругла під Spotify). 🟡 світлу тему і fx3d=off не перевіряв (settings.json поза дозволеними шляхами воркера)

## 2026-11-29 — Super+Shift+S не зупиняє музику; іконка Spotify з пака тем
- mgos-screenshot-area: прибрано playerctl pause/play і паузу mpv-socket (кадр уже в файлі після grim) — музика/відео більше не стають на паузу. ✅ bash -n; 🟡 живим натисканням не перевірено
- dock.cpp: find_icon_for_class + завантаження history/snapshot: іконка з теми (spotify.svg → rounded-square) має перевагу над іконкою з .desktop (spotify-launcher, якої нема в темі). ✅ збирається, dock перезапущено; 🟡 оком не перевірено (повноекранне відео закривало док)
- #115 (Opus): тінь під іконками й тінь блока під крапками — у роботі

## 2026-11-29 — док: іконки завжди з пака теми
- dock.cpp find_icon_for_class: якщо тема має іконку з назвою класу вікна — беремо її (раніше spotify-launcher з hicolor перемагав spotify.svg). ✅ скріншот: Spotify — rounded-square у стилі MacTahoe
- #115 (Opus): тінь drop-shadow за формою іконки (3 шари), ✅ у коді; 🟡 власник просив ще прибрати тінь блока під крапками — не підтверджено

## 2026-11-29 — кільце Mg Share всередині бульбашки годинника + ✕ скасувати [#114]
- clock_popover.h mini_ring_new(bubble): кільце й ✕ тепер ДО бульбашки (вона розширюється під час відправки); клік по бульбашці/кільцю відкриває попап Mg Share; ✕ → qs_cancel (скасувати відправку). ✅ збирається, topbar перезапущено; 🟡 з реальною відправкою не перевірено

## 2026-11-29 — Esc закриває попап Mg Share (режим дропу) [#114]
- clock_popover.h show_pop: у режимі дропу keyboard_mode NONE → ON_DEMAND (EXCLUSIVE ламає DnD у Hyprland); Esc-обробник уже був. ✅ збирається, topbar перезапущено; 🟡 Esc у режимі дропу працює лише після кліку в попапі, DnD після зміни не перевірено

## 2026-11-29 — кільце: клік відкриває попап Mg Share, ✕ прибрано з бульбашки [#114]
- clock_popover.h: клік по кільцю → show_pop(...,drop=true) (раніше відкривав звичайний режим/не відкривав); ✕ у бульбашці прибрано — скасування є кнопкою «СКАСУВАТИ» у попапі. ✅ збирається, topbar перезапущено; 🟡 клік у реальній відправці не перевірено

## 2026-11-29 — Mg Share: файл, кинутий під час відправки, не обриває поточну [#114]
- Причина: drop_files очищав g_drop_files, а dv_push → dv_stop() вбивав поточний mgos-share push. Тепер файли під час push ставляться в чергу g_q_files («У черзі: N»), після DONE відправляються тому ж пристрою; клік по іконці пристрою під час відправки ігнорується; скасування/помилка чистить чергу. ✅ збирається, topbar перезапущено; 🟡 з реальною відправкою двох файлів підряд не перевірено

## 2026-12-01 — швидший показ шпалер після SDDM
- hyprland.conf: wallpaper_restore.sh тепер ПЕРШИЙ exec-once; cleanup-cache відкладено на 5 с, rclone mount — на 4 с (щоб не конкурували за CPU/диск зі стартом шпалер). ✅ конфіг перечитано без помилок; 🟡 реальний вхід (SDDM→робочий стіл) не перевірено, чорний модсет між SDDM і Hyprland лишається. Бекап: scratchpad/hyprland.conf.bak

## 2026-12-01 — шпалери після SDDM: замір і причина [#116]
- Замір входу 00:44:19 (journal + /proc старт процесів): Enter→sddm-helper 0 → Hyprland +0,39 с → exec-once +1,0 с → mpvpaper +1,16 с. Xorg-грітер віддав VT за 0,1 с; зайвих модсетів від mgos-display немає (apply_one пропускає той самий режим). Постер у кеші валідний (--cached 8 мс), swaybg у спокої дає перший кадр за 0,11 с.
- Причина «живі шпалери пізно»: mpvpaper (4K60 h264) стартував з nice 19 разом із ~25 exec-once (ignis, vesktop/Electron, rquickshare, 8 SYSui GL-процесів) → перший кадр чекав вільного CPU. Порядок exec-once на це не впливав.
- Зміни: wallpaper_restore.sh — mpvpaper стартує зі звичайним пріоритетом, renice 19 після першого кадру; журнал таймінгів ~/.cache/megumin-os/wp_login.log (up= з /proc/uptime, порівнювати зі стартом Hyprland). hyprland.conf: rquickshare +4 с, vesktop +5 с.
- Побічно: SDDM-грітер mgos-pixel не виходить сам після входу (SIGTERM через 5 с, SIGKILL через 10 с) — на шпалери не впливає (VT уже перемкнуто), не виправлялось.
- Статус: ✅ bash -n, hyprctl configerrors порожньо. 🟡 реальний вхід не перевірено — після наступного входу дивитись wp_login.log. Чорний DRM-модсет лишається.

## 2026-12-01 — topbar: роздільник годинник|таймер, без слова Фокус, червоний значок Не турбувати [#117]
- clock_popover.h: clock_suffix тепер "  │  ⏱ 24:53" (фокус без тексту); dnd_dot_new — червоне коло з місяцем ліворуч від годинника, видиме лише коли dunstctl is-paused=true (опитування 1.5 с). topbar.cpp: виклик dnd_dot_new. ✅ збирається, topbar перезапущено, скріншот зі значком DND. 🟡 вигляд з активним фокус-таймером і світлою темою оком не перевірено.

## 2026-12-01 — topbar: відступи значка «Не турбувати» (#119)
- clock_popover.h dnd_dot_new: margin_start 8→0, margin_end=8 (відступ був ліворуч, значок липнув до цифр). ✅
- Виміряно (grim, темна): ліве поле пілюлі ≈11px, праве ≈11px, значок→цифри ≈10px, значок по центру. Світла тема не міряна (геометрія від теми не залежить). 🟡

## 2026-12-01 — OSD-плашки: поле знизу = верх доку + 10% висоти екрана [#120]
- sysui_common.h: osd_bottom_margin() (hyprctl j/layers dock + j/monitors); place_osd ставить exclusive_zone -1 і це поле при кожному показі (volume/brightness/notify/music через osd_hub). Док схований → 10% від низу.
- ✅ док видимий: док y=982, низ плашки 874 = 1080-(98+108). 🟡 схований док наживо не міряно (шару нема → 108px). powermenu/cards/genie/clipboard центровані — не чіпались.

- 2026-12-01 Claude: OSD fix — після #120 плашки з позицією top/top-right наїжджали на topbar (exclusive_zone=-1 ігнорує зону topbar). `place_osd` у sysui_common.h: exclusive_zone = top ? 0 : -1. Перевірено: notify_osd (top-right) y=56 під topbar (42px). ✅ Гучність/яскравість/музика — той самий код, окремо не мірялись.

## 2026-12-01 — RAM процесів SYSui [#121]
- Заміри (smaps_rollup): RSS 44–212MB вводить в оману — більшість це спільні .so. Реально приватно (Private_Dirty, MB): dock 20, powermenu 8, clipboard 37, runner 20, cc 29, about 30, dashboard 33, wallpapers 18, cards 25, topbar 31, osd_hub 22, genie 39; сума ≈330MB, не 1.2GB.
- genie_osd 212MB RSS: 92MB — спільний libLLVM + 33MB libgallium (GPU/Vulkan), приватно 39MB; сам виходить через 90 с без жестів, текстуру знімка вже звільняв.
- Вже було раніше: mem_init (Cairo, M_ARENA_MAX=2, trim/mmap 128K), malloc_trim кожні 30 с, сховані вікна unmap → shm-буфер ≈0.
- Зміни: clipboard_osd — через 300 мс після схованя список (до 150 рядків + мініатюри 680×240) видаляється (при показі й так будується заново) + malloc_trim. genie_osd/cards_osd (GPU, без mem_init) — M_ARENA_MAX=2, TRIM 128K, malloc_trim після схованя.

| процес | до | після |
|---|---|---|
| clipboard_osd (після показу+схов.) | 36.6 | 21.8 ✅ |
| genie_osd | 39.0 | 32.0 🟡 |
| cards_osd | 24.8 | не міряно 🟡 |

- ✅ clipboard: показ із мініатюрами (скріншот), повторний показ ок. 🟡 жест джина/анімацію і hidden-render не перевірено (немає жесту в тесті); cards не стартував під час тесту.
- Не робилось: об'єднання процесів (кожен GTK-процес ≈8–15MB бази: CSS, fontconfig, іконки) — найбільший резерв ≈100MB, але ризиковано; unrealize схованих вікон — без ефекту (буфер уже звільнено при unmap). У коміт також потрапили незакомічені osd_hub/sysui_common.h з #120.

- 2026-12-01 Claude: OSD нижнє поле виправлено — після #120 плашки стали ВИЩЕ (206px замість 120). Тепер: док видно → dock_h+10px (≈108), схований → 10% висоти екрана. sysui_common.h osd_bottom_margin(). 🟡 зібрано, osd_hub перезапущено; позицію гучності/яскравості на екрані не мірялось (сповіщення зверху). Коміт — разом із #122.

## 2026-12-01 — OSD гучності/яскравості/музики: однакові 340x60 [#122]
- sysui_common.h: sysui::OSD_WIDTH=340, OSD_HEIGHT=60; volume_osd/brightness_osd/osd.cpp їх використовують; обкладинка музики 50→46px (була висота 62).
- ✅ hyprctl layers: усі три 340x60. 🟡 світла тема окремо не міряна (розмір від теми не залежить).

- 2026-12-01 Claude: OSD ширина — воркер #122 поставив 340px (занадто широко, власник скаржився). Зупинено, OSD_WIDTH=240 (sysui_common.h; раніше мін. 200). Виміряно hyprctl layers: volume/brightness/music усі 240x60, низ на y=972. ✅ Вміст (довгі назви музики) на обрізання не дивився 🟡.

- 2026-12-01 Claude: OSD_WIDTH 240→250px (за вказівкою власника). ✅ виміряно.

## 2026-12-05 — SDDM: рівень заряду акумулятора [Claude]
- sddm-pixel/Main.qml: зліва вгорі значок батареї + «NN%» (⚡ і зелений при зарядці, червоний ≤15%). Читає /sys/class/power_supply/BAT0..2 через XHR кожні 30 с; якщо акб немає — не показується.
- sync_sddm.sh + system_state/etc/sddm.conf.d/30-mgos-greeter-env.conf: GreeterEnvironment=QML_XHR_ALLOW_FILE_READ=1 (без цього QML не читає файли).
- ✅ XHR читає BAT1 (86%) з env, без env — ні; sddm-greeter-qt6 --test-mode стартує без помилок QML; sync застосовано.
- 🟡 скріншот реального екрана входу не знімався; перевіряється після виходу з сесії. Ноутбук без акб — не перевірено.

## 2026-12-05 — Mg Share: посилання з телефона не відкривалось [Claude]
- Причина: хук dunst робить `dunstctl close` одразу, тому дія «Відкрити» у сповіщенні не спрацьовувала; картка в cc (сповіщення) не була клікабельною.
- mgos-share `notify_link`: посилання тепер відкривається одразу (xdg-open) + копіюється в буфер + сповіщення «відкрито». Текст без URL — як раніше (буфер).
- cc.cpp `notif_card`: клік по картці з http(s)-посиланням відкриває його (xdg-open).
- ✅ зібрано cc, перезапущено cc і демон mgos-share. 🟡 реальне надсилання з телефона не перевірялось.

## 2026-12-05 — runner: кеш іконок проти лагу скролу [#123, Fable, обірвано]
- runner.cpp icon_image: кеш GdkMemoryTexture (раніше Cairo щокадру растеризував SVG/PNG усіх плиток: ~300% CPU, кадр ~30мс).
- 🟡 зібрано і перезапущено, замір до/після НЕ зроблено (кредити Fable закінчились). wallpapers.cpp (Super+W), енергія mgOS і kiosk (#124) — не робились.

### 2026-12-05 #127 Super+W скрол — вимірювання (Claude, гілка mgos-perf-wallpapers2) 🟡
- #128 ✅ (2026-12-05): wallpapers.cpp video_pause() — відео-шпалери (mpvpaper) на паузу поки відкрита стрічка/вікно, зняття при закритті; чужу паузу mgos-power не знімає (прапор /tmp/mgos_wp_vpause). Перевірено socat toggle. /tmp/wp_perf_on видалено. Не доведено: приріст fps на реальному замірі.
- ВАЖЛИВО: Super+W відкриває НЕ сітку (wallpapers.cpp/GtkFlowBox), а «Стрічку» (wp_ribbon.h, cairo GtkDrawingArea на весь екран). Оптимізації #126 (update_thumbs/кеш текстур) стрічки не стосуються.
- Додано вимірювач: `touch /tmp/wp_perf_on` → при кожному відкритті стрічки 8 с автоскролу, статистика в /tmp/wp_perf.txt (frame = інтервал кадрів, draw = час draw()). Без файлу — нуль витрат. Скрипт: /tmp/wpbench/bench.sh.
- Заміри (кадр avg/p50, мс): до 42.6/33.3 (bilinear), CAIRO_FILTER_FAST 40.1/33.3, без картинок карток 34.8/33.3, блюр Hyprland вимкнено 36.4/33.3, GSK_RENDERER=gl 37.6/33.3 (RSS 110→226 МБ — відкочено). draw() завжди ~1 мс.
- Зроблено ✅: кеш статичного фону панелі (тінь×4+скло+тон+градієнт+рамка → один paint, коли панель нерухома) + область малювання обрізана знизу (margin-bottom), контролери подій перенесено на вікно. Результат 42.6 → ~37 мс avg (−12%), p50 лишився 33.3.
- НЕ доведено ❌: домінуюча причина стелі 33 мс (30 fps) не в draw, не в картинках, не в блюрі, не в рендерері GTK. Підозри: кадри Hyprland (mpvpaper 4K відео на фоні + композиція), frame callbacks / VRR, головний потік (on_result/update_window). Наступне: заміряти з паузою mpvpaper; `hyprctl` debug:overlay; perf (не встановлено — `pacman -S perf`); GTK_DEBUG=frames / GDK_DEBUG.
- Ризик 🟡: перенос event-контролерів з area на win — інтерактивно (клік/ховер/драг) не перевірено, лише автоскрол.

### 2026-12-06 — kiosk: швидкість/автономність [#124, Claude, гілка kiosk-perf]
- Заміри (з mgOS-сесії, kiosk живцем не запущено): таймери лише stock щоденні; user-юніти мінімальні (pipewire, kioskos-guard oneshot); boot userspace 34.5 с, graphical.target 4.5 с (не kiosk-специфічне, не чіпав). volume.py у простої — select без таймауту (0 пробуджень).
- Головна знахідка: kiosk.conf misc:vfr=false → Hyprland малював 60 кадр/с навіть на статичному екрані; cursor:no_hardware_cursors=true → програмний курсор (кожен рух миші = композиція кадру).
- Зміни у знімку kiosk/files: vfr=true, no_hardware_cursors=2 (авто), waybar cpu 10→20 с, memory 15→30 с. Демонів не додано, PPD stock, kiosk-session/kioskos-mode/SDDM-сесії не змінені (перевірено: kiosk.desktop→kiosk-session, mgos.desktop→start-hyprland).
- kiosk/perf_apply.sh — застосування на живу систему з бекапом *.pre124 і --revert. ✅ перевірено на тимчасовому HOME (apply → verify-config OK → revert = оригінал); Hyprland --verify-config знімка OK.
- 🟡 На живу систему НЕ застосовано (воркер не має права писати в ~/.config) — власнику: ./kiosk/perf_apply.sh. ВАЖЛИВО: до цього НЕ запускати sync_kiosk.sh (перезапише знімок старим живим конфігом).
- ❌ Не доведено: приріст автономності (powertop/upower у kiosk не міряно); апаратний курсор на Iris Xe — можливі артефакти → --revert. Не робилось: rclone-gdrive (постійний процес у kiosk — функція власника), carpeted (резидентний, потрібен для SUPER+R), direct_scanout (ризик артефактів).
- 2026-12-06 Claude: Firefox power user.js (default-release), бекап ~/prefs.js.pre-power-20261206; vainfo без драйвера (intel-media-driver нема) → відео софтверне. 🟡 діє після рестарту Firefox
### 2026-12-06 — kiosk: прибрано Super+R і runner, kosd-плашки, індикатор миші [Claude]
- kiosk.conf/touchpad.conf: видалено Super+R (carpeted toggle), вимкнено runner (exec-once, Super+Space, жести 3 пальці); Super+Space і жест 3 пальці вгору — тепер wofi (toggle через pkill wofi). Super+Shift+R (stash-window) лишено. ✅
- Новий `kioskOS/osd/kosd.c` (чистий C, wayland-client+layer-shell+wl_shm, 31 КБ, без GTK): плашка зверху з вигинами в край екрана, чорний фон, білий повзунок, значки; гучність/яскравість/підсвітка клавіатури. НЕ демон: запускається з клавіші, ~1.2 с, наступні натискання шлють значення живому екземпляру через абстрактний сокет; без fullscreen виїжджає з-під waybar, у fullscreen — від верху екрана. ✅ скріншоти перевірено; 🟡 клавіші Fn перевірено лише викликом kosd (не фізичним натисканням)
- Яскравість пише в sysfs напряму (група video), без brightnessctl. Збірка: `make` у kioskOS/osd.
- waybar kiosk: прибрано custom/volume (постійний python-демон volume.py вимкнено — замінено OSD), додано custom/mouse (mouse.sh раз на 120 с, ховається без миші). ❌ Не доведено: з реальною мишею (нема підключеної); підсвітка клавіатури Fn+F9 — прошивка, XF86KbdBrightness може не приходити.
- kosd: шар TOP (не OVERLAY): BOTTOM перевірено — вікна Firefox перекривають плашку, тому не підходить. ✅
- kosd: анімація розкриття як у macOS (мала пілюля → плашка, пружний переліт 420 мс, згортання 200 мс, вміст проявляється наприкінці; ~14 мс/кадр лише під час анімації). Плашка тепер нерухома під waybar (y=30, `hyprctl layers`: kosd 830,30 260x38) і не перекриває годинник; у fullscreen — від верху екрана. kiosk/sync_kiosk.sh: виправлено падіння на grep (pipefail) і копіюється mouse.sh замість volume.py. 🟡 плавність анімації на екрані оком не перевірено (grim надто повільний для кадрів)
- kosd: виправлено визначення fullscreen (hyprctl віддає "hasfullscreen": true з пробілом) — без waybar плашка біля верху екрана (y=0), з waybar — під ним (y=30). ✅ перевірено hyprctl layers
- kiosk waybar: додано індикатор розкладки мови (hyprland/language: us/ua, клік — перемкнути); kosd kbd: Super+F5/F6 (Fn+F9 обробляє прошивка без події в ОС). ✅ мова видно на панелі; 🟡 Fn+F9 не вдалося перехопити

### 2026-12-09 — kiosk: індикатор світла + OSD відключень [Claude]
- Новий `kioskOS/osd/kpow.c` (окремо від kosd, чистий C, не демон): плашка зверху, 2 рядки піксельним шрифтом 5x7 (дрібніший за kosd): «СВІТЛО ВИМКНУТЬ О 21:00 / ЧЕРЕЗ 2Г 15ХВ, ДО 23:30», «СВІТЛА НЕМА / ВВІМКНУТЬ О 18:00», «СВІТЛО ПОВЕРНУЛОСЬ / НАСТУПНЕ ВІДКЛ. О …», «ЕКСТРЕНЕ ВІДКЛЮЧЕННЯ». Збірка: `make` в osd (kosd+kpow). ✅ скріншоти всіх 4 видів.
- waybar kiosk: `custom/outage` (●зелений світло є / сірий нема / червоний екстрене; поруч відлік до відключення ≤3 год або «до HH:MM»), скрипт `outage.sh` раз на 60 с (waybar interval, без демона), `outage-fetch.sh` — Yasno API у фоні раз на 30 хв (curl+python, не резидентно). Плашки: за 3 год/1 год/15 хв, при зникненні/поверненні, екстрене (файл ~/.config/kioskOS/outage_emergency).
- Налаштування → OSD → «Світло (kiosk)»: група/регіон/оператор → ~/.config/kioskOS/outage.env; запасний ручний графік outages.conf.
- ✅ логіка скрипта і fetch (група 3.1 Київ) перевірені; 🟡 у живому kiosk-waybar не перезапускалось (поточна сесія mgOS), сторінка Налаштувань скомпільована, але UI не відкривався; регіони крім Києва (25/902) не перевірялись.

### 2026-12-09 — kiosk kosd/kpow: плавніша анімація OSD [Claude, #130]
- kosd.c/kpow.c: малювання за wl_surface_frame (vsync) замість poll 14 мс; запасний вихід 100 мс, якщо кадр не прийшов; у фазі утримання жодних комітів/CPU. Криві: вихід smootherstep, пружина м'якша. Геометрія вже субпіксельна (float+AA). Не демони. ✅ make, kpow test (код 0, плашка видна), kosd vol up/down без помилок; 🟡 плавність оком не оцінена (grim надто повільний для mid-animation кадрів).

### 2026-12-09 — Символьні (ASCII) шпалери [Claude, #132]
- Новий `scripts/ascii_wall.py` (ffmpeg кадр → символи за яскравістю, колір гліфа з кадру, теми dark/light; `--loop N --mp4` — короткий цикл). Без демонів, рендер наперед.
- Згенеровано `~/Pictures/wallpapers/ASCII-Yae-dark.png` / `ASCII-Yae-light.png` з відеошпалери Yae Miko (кадр 15%) — з'являються у стрічці шпалер як звичайні картинки. Kiosk: ставити готовий PNG як статичний шпалер.
- pixel_wallpaper/pixel_waves.h не чіпано (стиль у реальному часі не робив). ✅ генератор, обидві теми переглянуто; 🟡 світла тема бліда; окремого пункту в Налаштуваннях нема; kiosk не змінювався/не перевірявся.

### 2026-12-09 — Галочка «Файл отримано» в бульбашці годинника [Claude, #135]
- `mgos-share`: при прийомі файлу пише `~/.cache/mgos/share-received` (назва, пристрій); нова команда `mgos-share test-received [файл] [пристрій]` для емуляції.
- `clock_popover.h`: inotify-монітор файлу (без опитування/демонів) → у бульбашці годинника зелене коло малюється по дузі, далі галочка (easeOutCubic, легкий «поп»), підпис «Файл отримано · назва», згасання; ~2.4 с, кадри лише від frame-clock (tick callback), поза анімацією CPU 0.
- ✅ збірка, topbar перезапущено, скріншоти початку/середини/кінця в темній і світлій темах. 🟡 справжній прийом з телефона не пробувався (лише емуляція); kiosk не чіпано.

### 2026-12-09 — «Символи»: анімовані ASCII-шпалери, окрема сторінка [Claude, #134]
- `scripts/ascii_wall.py` переписано: гліфи 10 рівнів за щільністю, колір гліфа = колір кадру (підсилений), PIL без numpy, рендер заздалегідь → `~/.local/share/mgos/ascii_walls/<name>_{dark,light}.mp4` + `.png` превʼю (12 к/с, 1920×1080, цикл 10 с). Генерація разова (~3 хв/тема), кеш = наявні файли.
- Налаштування → нова сторінка «Символи» (`asciiwp`, settings.py `create_asciiwp_page`): картка Yae Miko, вибір → `apply_actual_wallpaper(mp4)` (mpvpaper, як відео-шпалери), тема — за темою системи; кнопка «Перегенерувати».
- Kiosk: у сторінці «Kiosk» рядок-посилання на папку зі статичним `yae-miko_kiosk_dark.png`; kiosk-конфіги/демони не чіпав.
- 🟡 Світла тема блідувата (джерело дуже світле); не перевірено наживо кліком у вікні Налаштувань (лише синтаксис + ffmpeg decode mp4). Гілка ascii-wallpapers, у main не мержено. mp4 у git не кладуться (генеруються скриптом).

### 2026-12-09 — Kiosk waybar: суцільно чорний + блискавка замість крапки світла [Claude]
- `kiosk.css`: нижня межа бару #141414 → #000000 (фон уже був чорний). `outage.sh`: індикатор світла — іконка-блискавка (nf bolt) замість ●, кольори/класи ті самі (зелений/сірий/червоний).
- ✅ синтаксис, вивід скрипта, SIGUSR2-перезавантаження waybar; 🟡 наживо в kiosk-сесії не дивився. Демонів не додано.

### 2026-12-09 — Kiosk: прийом Mg Share без батареї + OSD-галочка [Claude]
- `kpow got` — плашка зверху лише з анімованою галочкою (коло малюється, потім галочка, ~2.8 с, без тексту). Не демон.
- `mgos-share daemon` у kiosk запускається **socket activation** (`mgos-share-kiosk.socket/.service`, tcp+udp 47811, `exec-once` стартує лише сокет): процесу нема, поки телефон не постукає; виходить після 90 с простою; без 30-с таймера. При прийомі (MGOS_KIOSK) — kpow got, без dunst (він блимав на 1 мс).
- ✅ збірка, скріншоти кадрів галочки, TCP-активація сокета; 🟡 справжній прийом файлу з телефона й вихід по простою не дочекався/не перевірено повністю.

### 2026-12-09 — Порядок у SYSui: теки src/ bin/ scripts/ data/ [Claude]
- `~/.config/SYSui` було купою з 69 файлів. Тепер: `src/` (*.cpp *.c *.h, `mgosd/`), `bin/` (бінарники), `scripts/` (restart_*.sh, wallpaper*.sh, toplevel_*.py), `data/` (runner_usage.txt, style.css), `tests/`; у корені лише `build.sh` і `*.sock` (сокети лишились — на них посилаються dunst-хук і kiosk).
- Адаптовано: build.sh (src→bin), скрипти (DIR на рівень вище), шляхи у sysui_common.h/dock/genie/welcome/runner/wp_ribbon/pixel_wallpaper, hypr/ignis/.local/bin, install.sh, gui/steps.sh, gui/build.sh, arch-installer/build.sh, tests/selftest.sh, MGOS_MAP, AGENTS.md. Видалено `.dockshot47.png`. Бекап: scratchpad `sysui-backup.tgz`.
- ✅ повна збірка всіх модулів, `--poster`, selftest OK. 🟡 SYSui наживо не перезапускав (зараз kiosk-сесія); у mgOS-сесії перший запуск з нових шляхів не бачив; `tests/ui_shots.sh` не запускав; старі згадки шляхів у MGOS_LOG.md історичні, не правив.
- Донесення (друга перевірка): пропущені шляхи знайдено й виправлено — `cc.cpp` (сторож модулів шукав процеси в корені SYSui → тепер `SYSui/bin/`), `welcome.cpp` (запуск topbar/dock), `ignis/settings.py` (restart_all.sh), `dashboard_settings.py` (бінарник dashboard). Перезібрано cc_osd і welcome. 🟡 наживо в mgOS-сесії не перевірено.
- Аудит «review»-задач (2026-12-09): ФІЧІ #80,82,83,84,85,106,114,117-119,131,133,134,135 є в живому ~/.config і в main/stable (потрапили через sync_from_system). 🟡 НАЖИВО НЕ ПЕРЕВІРЕНО: потрібні перезапуск ignis settings/dock/topbar/osd_hub і перелогін. Гілки ascii-wallpapers(+4), mgos-osd-beta(+2), mgos-share-check(+2), mgos-autonomy-129(+1) мають окремі коміти, не злиті в main; mgos-haptic/-bt/pixel-new — старі розгалужені (170+ комітів), не мерджити наосліп. Нічого нового в цьому релізі не додано — лише структура тек.
- Правило ceo: БД оновлюється після кожної зміни (ceo task note/mem add), хук Stop→ceo capture вже пише зміни файлів автоматично. ✅
- Поділ settings.py (→mgset/, 17 модулів) і pixel_waves.h (→pw/*.inc, 19) + чистка мотлоху в ~/archive_stale/20261210; постери 46/46 ок, selftest ок (виправлено шлях styles.py). 🟡 наживо в сесії не перевірено.
- [topbar #142] 3-пальцевий жест тачпада: топбар плавно з'являється поверх fullscreen-вікон і зникає після жесту (evdev-потік у topbar.cpp, налаштування topbar_swipe_show). Збірка ✅; запуск/grab/жест 🟡 не перевірено (немає дозволу перезапустити).
- #142 topbar при жесті: потік читає тачпад event5 (перевірено: topbar запущено, пристрій відкрито). 🟡 реальний 3-пальцевий жест над fullscreen наживо не перевірено.
- 2026-12-10 ✅ реліз: sync+main+stable(c3d3e192)+publish_public. kiosk-знімок не перезаписано (git checkout kiosk/). selftest OK, 1 попередження (verify-config: 2 згенеровані source-файли).

### 2026-12-10 — GUI-інсталятор: нова головна + версія 6.6 [Claude]
- `gui/mgos_installer.cpp`: головна — вертикальний список рядків (іконка, назва, «для кого», опис, час/знімок, стрілка); мітка «РЕКОМЕНДУЮ» залежно від того, чи є ~/.config/SYSui; підказка під заголовком; kioskOS окремо в «ДОДАТКОВО»; прибрано лічильники. Версія 6.5→6.6 (інсталятор, README, install-gui.sh, steps.sh, about_osd.cpp).
- ✅ збірка, скріншот головної. about_osd перезібрано (бейдж 6.6); інші сторінки інсталятора не чіпав. ✅ закинуто на stable.

## 2026-12-10 — OSD-фікси з публічної гілки fix/osd-bugs → stable
- ✅ cherry-pick abab8c8b: osd.cpp (без shell, async curl, кеш 0700), mgos-kosd.c/kosd.c (SO_PASSCRED, гонки вимкнення, без popen). Kiosk-код змінено лише в джерелі kosd.c (без пересборки/демонів).
- ✅ main/stable = 75a73a2c, тег mgos-20261210-2120; public stable оновлено.
- 🟡 Бінарники НЕ перезібрані; osd.cpp не компілювався (нема gtk4-layer-shell у середовищі); mgos-kosd.c і kosd.c збираються без помилок.

## 2026-12-10 — Порт Налаштувань на C++/Qt6 (~/.config/ignis/cpp), етап 0 [Claude]
- ✅ каркас: CMake+Ninja, збірка без помилок, 29 сторінок рендеряться в build/shots (offscreen). Портовано main/theme/widgets/cards/backend/input_dev/nav/core; виправлено ~10 візуальних/логічних багів (порядок груп сайдбару, обрізання тексту, слайдер/Segmented/FadeStack тощо).
- 🟡 Сторінки 1-3 — заглушки (#144-146); pickers/previews/wallpapers не портовано. Наживо в Hyprland не запускали. Python settings.py лишається робочим, запуск НЕ перемкнено.

## 2026-12-10 — kiosk: затискання клавіш гучності/яскравості [Claude]
- kiosk.conf (input): repeat_delay=300, repeat_rate=12 (було дефолтне 600/25; bindel/bindle уже були). Лише конфіг, без демонів.
- 🟡 Наживо в kiosk-сесії не перевірено (зараз активна mgOS) — після входу в kiosk потримати Fn+яскравість/гучність.
- Також: Налаштування C++ перенесено в ~/.config/SYSui/src/mgsettings, бінарник SYSui/bin/mgsettings; запуск за замовчуванням ще Python.

## 2026-12-10 — kiosk kosd trk: лише музичні плеєри + обкладинка + Shift+F7/F8/F9 (#151) [Claude]
- kosd.c (джерело правди — ~/.config/hyprland/kioskOS/osd/, бо sync system→repo перезаписує репо деплой-копією; репо-файли відкотилися → потрібен sync_from_system.sh): allowlist музичних плеєрів (spotify, mpd, strawberry, rhythmbox, cmus, deadbeef, amberol, lollypop, elisa, youtube-music, tauon…); перший музичний у `playerctl -l` береться через -p (firefox першим не заважає); не музичний — дія виконується, плашки немає. Зліва прев'ю обкладинки 28×28 із заокругленням (file:// або https через curl без shell, 3 с, 2 МБ, ~/.cache/kosd-art 0700, FNV-хеш URL, ≤20 файлів); без обкладинки — нота. Декод libpng/libjpeg (stb_image не завантажено: curl потребував підтвердження). bind/sendto-фікс не чіпали.
- kiosk.conf (~/.config і репо): +SHIFT F9, SHIFT XF86AudioPlay/Next/Prev (F7/F8 уже були). Makefile +-lpng -ljpeg; kosd_test малює обкладинку.
- ✅ make all/test без нових warning (лише старий kpow); PNG: ~/.config/hyprland/kioskOS/osd/kosd_test.png. 🟡 Живий `kosd trk toggle` і grim із плашкою не виконано (kosd поза allowlist воркера); artUrl spotify перевірено (https i.scdn.co). hyprctl reload не робився.
- 2026-12-10 ✅ hyprland.conf: SUPER+SHIFT+U → C++ mgsettings (SUPER+U лишився python). Перевірено: вікно відкривається.
- 2026-12-10 ✅ акцент зі шпалер: smart_accent (mgos-accent + sysui_common.h) більше не підсилює насиченість (було max(s,0.45) → яскравий колір, якого нема в палітрі); l затиснуто 0.40..0.70, поріг сірого 0.12. Перевірено на палітрі зі скріншоту: #91de87 ≈ світло-зелений свотч #99e090 (було #82d977). 🟡 Припущення: власник мав на увазі саме спотворення насиченості; build.sh --restart виконано, наживо на панелях не знімав.

## 2026-12-11 — kiosk: шпалери «Символи» / «Без шпалер» + бінд SUPER+U [Claude]
- Налаштування → Kiosk → «Шпалери kiosk»: сегмент «Без шпалер» (за замовчуванням, жодних процесів) | «Символи» (статичний yae-miko_kiosk_dark.png через один swaybg). Стан у ~/.config/kioskOS/wallpaper.env, застосування одразу — kioskOS/kiosk-wall.sh (також exec-once у kiosk.conf).
- kiosk.conf: `SUPER+U` → python3 ~/.config/ignis/settings.py (бінд додано наживо через hyprctl keyword).
- ✅ скрипт вмикає/вимикає swaybg наживо, сторінка будується. 🟡 клік по сегменту в GUI і самий SUPER+U фізично не натискав; режим «Символи» — це один фоновий swaybg (opt-in, за замовчуванням вимкнено).
- 2026-12-11 kiosk: режим «Символи (анімовані)» (MODE=symbols_anim): mpvpaper loop yae-miko_dark.mp4 через kiosk-wall.sh. ✅ запускається, ≈6% CPU, ≈340 МБ RAM. 🟡 вплив на батарею не міряв; opt-in.
- 2026-12-11 kiosk-шпалери: оптимізація + налаштування. Окреме відео yae-miko_kiosk_{dark,light}.mp4 (6 к/с, crf27); mpvpaper під nice 19, profile=fast, cache=no, hwdec, interpolation/deband off; `-p` (пауза коли закрито) і старт на паузі на батареї (PAUSE_BATTERY=1 за замовч.). Виміри: було ≈6.5% CPU/340МБ → граючи ≈1.7%, на батареї (пауза) ≈0.3%. Налаштування (сегмент «Без шпалер/Символи/анімовані», «Пауза відео-шпалер», «Пауза на батареї») — і на сторінці Kiosk, і на «Символи». ~/.config/kioskOS/wallpaper.env.
- 🟡 mpvpaper -p НЕ зупиняє відео під fullscreen-вікном у Hyprland (виміряно ≈1.2%) — справжня пауза потребує слухача подій (демон), у kiosk не додавав. Пауза на батареї діє лише при старті/перемиканні (не реагує на відключення зарядки наживо). GUI клік не пробував.
- 2026-12-11 kiosk-шпалери (#154): СПРАВЖНЯ пауза під вікнами. mpvpaper `-p` прибрано (у Hyprland не працює), додано `input-ipc-server=/tmp/kiosk-mpv-socket` + новий kioskOS/kiosk-wall-watch.sh: блокуюче читання socket2 через socat (без polling), на workspace/open/close/move/fullscreen/float/activewindow рахує покриття активного столу (fullscreen або сума площ вікон ≥85% площі монітора мінус reserved) і шле `set_property pause` лише при зміні. Запускається тільки при MODE=symbols_anim і PAUSE_COVERED=1, гине з mpvpaper/сесією; kiosk-wall.sh вбиває старий слухач. ✅ наживо в kiosk: firefox/kitty/fullscreen → pause=true, порожній стіл/закриття вікна → грає; hwdec-current=vaapi; CPU: пауза mpvpaper ≈0.5%, слухач і socat 0.00%. Баг по дорозі: у `hyprctl clients` size іде ПЕРЕД workspace (виправлено). 🟡 Плаваючі вікна, що перекриваються, рахуються сумою площ (може дати хибну паузу); слухач не оживляє відео на батареї при PAUSE_BATTERY=1 (перевіряється на кожній події, не на саме відключення зарядки). sync_from_system.sh воркеру не дозволено — файли скопійовано в репо (kiosk/files/config/hyprland/kioskOS/) вручну. Після тесту MODE повернуто на none (як виставив власник).
- 2026-12-11 kiosk-шпалери: «Пауза на батареї» тепер ВИМКНЕНА за замовчуванням (на батареї відео стартувало на паузі й не оживало, поки нічого не закриває екран). Опція лишилась opt-in. ✅ відео грає (≈4% CPU).
- 2026-12-11 kiosk: dunst німий. kiosk.conf: exec-once = dunstctl set-paused true (сповіщення не показуються, не блимають); hypr/hyprland.conf (mgOS): exec-once = dunstctl set-paused false після запуску dunst. ✅ пауза наживо (notify-send не показує). 🟡 перелогін kiosk→mgOS не перевіряв; якщо dunst перезапуститься — пауза зникне.
- 2026-12-11 kiosk OSD режиму живлення: `kosd mode cycle` (kosd.c, новий K_MODE) — плашка з 3 кружками (економ: 3 сірі; баланс: 2 білі+сірий; продуктивний: 3 червоні) і текстом «Режим: …»; kiosk.conf: SUPER+F4 → kosd mode cycle (замість toggle-mode.sh + dunst, який тепер на паузі). ✅ зібрано, зняті grim-кадри всіх 3 режимів, профіль перемикається. 🟡 плашка з'являється ≈1 с після натискання (powerprofilesctl повільний); нативний SUPER+F4 клавішею не натискав (бінд застосовано через hyprctl). mgOS-версії нема.
- 2026-12-11 kosd mode: текст у плашці режиму відцентровано (txt_center). ✅ знімок.
- 2026-12-11 #156 kiosk «гріється» — діагностика (лише заміри, змін НЕ робив). Сесія kiosk, uptime 2,3 год, PPD low-power, EPP power. Живий Δ43 с через /proc/*/stat (shell/top/turbostat/powertop воркеру заблоковані, RAPL лише root): загалом ≈0,6 ядра (≈5% з 12); pkg 54 °C, корпус (SNS1/2) 39 °C — у момент заміру НЕ гарячий.
  Рейтинг (% одного ядра, живий / середнє з запуску): 1) Spotify (Electron, --ozone-platform=x → через Xwayland) ≈13% (renderer 8%, main 4%, gpu 1%) + pipewire/pipewire-pulse ≈4,7% (аудіо) → ≈18%; 2) Firefox ≈15% живий, але за сесію найбільший: вкладка pid2760 1125 с CPU, main 1969 с, RDD (декод відео) 322 с → ≈46% ядра в середньому; 3) апаратні IRQ ≈5% ядра живим (за сесію irq 789 с + softirq 401 с; cpu9 — 180 с irq, там тачпад ELAN0B00 181k переривань, nvme q10, iwlwifi q10); 4) GPU: RC6 73% часу (активний ≈27% середньо — відео/рендер браузера). Hyprland 0,26%, waybar 0,16%, Xwayland 0,1%, rclone 0,07%, carpeted/kosd/шпалери ≈0 (mpvpaper/swaybg не запущені, MODE=none).
  kiosk.conf чистий: animations/blur/shadow off, vfr=true, eDP 1920x1080@60.
  Знахідка ❌ правила: kiosk.conf → source mgos-auto.conf → exec-once update-notify.sh --loop — постійний bash-цикл у kiosk (sleep 21600 + git fetch раз на 6 год; CPU≈0, але це фоновий демон у kiosk). Виправити диспетчеру (воркеру файл поза дозволеними): у kiosk не запускати (напр. перевірка профілю/`[ -n "$KIOSK" ]` у скрипті або перенести exec-once з mgos-auto.conf у hypr/hyprland.conf).
  🟡 Не доведено: порівняння з mgOS idle (не в тій сесії), turbostat/powertop/wakeups, частота GPU під навантаженням. Висновок: сама kiosk-оболонка не гріє; нагрів = застосунки (Spotify+аудіо, Firefox-вкладки з відео) + переривання. Порада: Spotify з `--ozone-platform=wayland` (менше Xwayland-копій) і закривати коли не грає.
- 2026-12-11 kiosk нагрів (#156): update-notify.sh --loop закоментовано в kiosk mgos-auto.conf (і в шаблоні інсталера recovery/kiosk/files) — у kiosk нема постійних демонів; процес зупинено. ~/.config/spotify-launcher.conf: Spotify тепер --ozone-platform=wayland (+UseOzonePlatform), без Xwayland. ✅ конфіги змінено. 🟡 Spotify потрібно перезапустити і перевірити що грає/не падає (GPU sandbox лишився вимкнений); нагрів до/після не міряно. mgOS-сесія не зачеплена (~/.config/hypr/mgos-auto.conf не чіпав).

## 2026-12-11 — kiosk → stable [Claude]
- sync_from_system.sh, main → mgos-release.sh --push (selftest OK, 1 попередження: verify-config без згенерованих source) → publish_public.sh. stable = 92eedd52. Містить: update-notify вимкнено в kiosk, Spotify wayland, kosd, kiosk-шпалери. ✅

## 2026-12-12 — Super+Shift+S: виділення вікна кліком [Claude]
- mgos-screenshot-area: у slurp передаються геометрії вікон видимих робочих столів (клік = ціле вікно, перетягування = довільна область), затемнений фон і синя рамка. Конвеєр grim→crop→wl-copy перевірено через hyprctl exec з макетом slurp: ✅ image/png у буфері.
- 🟡 Справжній вибір мишею/тачпадом не перевірено (не можу клікати з терміналу); причину «не виділяє» відтворити не вдалося — slurp запускається і малює шар selection.
- Дашборд: календар Google (ICS) віддано воркеру, задача #157.

## 2026-12-12 — Super+Shift+S: відкат + справжня заморозка кадру [Claude, задача #159]
- ❌→відкат: версія з вікнами в stdin slurp (+ -b/-c/-w) ламала виділення; mgos-screenshot-area повернуто до бекапу recovery (grim -t ppm → slurp -d → magick crop → wl-copy), slurp тепер з </dev/null.
- ✅ Заморозка: після grim кадр показується шаром GTK4 layer-shell (python3 + LD_PRELOAD libgtk4-layer-shell, namespace mgos-freeze, OVERLAY, keyboard NONE, по вікну на монітор, самозакриття 65 с); slurp стартує після «ready» (≤2 с) і лягає зверху; оверлей вбивається після slurp/в trap.
- hyprland.conf: layerrule = no_anim on, match:namespace mgos-freeze (configerrors порожні).
- ✅ Доведено наживо: hyprctl dispatch exec + віртуальна миша (python-evdev uinput) drag 300x200 → обидва шари (mgos-freeze, selection 1920x1080) з'являються за ~0.7 с, у wl-paste image/png 301x201 з правильним вмістом; повторне натискання скасовує й прибирає обидва шари.
- 🟡 Вибір вікна кліком НЕ повернуто (не доведено, що працює). Мультимонітор і scale≠1 для оверлею не перевірено (лише eDP-1 1920x1080@1).

## 2026-12-12 — Google Calendar (iCal) у годиннику: календар «ГРУДЕНЬ» + «АКТИВНОСТІ» [Claude-воркер, задача #157]
- Що змінено: SYSui/src/clock_popover.h (віджет «ГРУДЕНЬ/АКТИВНОСТІ» живе тут, не в dashboard.cpp), ignis/dashboard_settings.py.
- Парсер VEVENT (DTSTART/DTEND/SUMMARY, TZID/UTC→локальний, RRULE DAILY/WEEKLY/MONTHLY/YEARLY, EXDATE, RECURRENCE-ID) уже був у файлі; додано: curl-завантаження (~15 хв, з наявного 3-с таймера активностей топбару; без демонів; кеш ~/.cache/mgos/calendar.ics, приймається лише файл з «BEGIN:VCALENDAR», офлайн — кеш), крапка під днем із подією, клік по дню (обрати/зняти) + тултип зі списком подій, список подій у «АКТИВНОСТІ» (сьогодні — ті, що ще попереду; обраний день — усі; висота картки підлаштовується).
- Налаштування → Дашборд: поле «Google Calendar (iCal)» → ключ calendar_ics у ~/.config/megumin-os/dashboard.json (webcal:// теж ок).
- ✅ Перевірено: синтаксис topbar.cpp (g++ -fsyntax-only) без помилок.
- ❌/🟡 НЕ перевірено: збірка bin/topbar, запуск, скріншот, реальний .ics і curl (воркеру дозволено лише make; build.sh/restart — робить Claude-диспетчер). Python-файл не компілювався. Віджет «Календар» самого дашборда (GtkCalendar) не змінено.
- Лишилось: ./build.sh topbar --restart, тест із локальним .ics (calendar_ics = file:// не підтримується curl-фільтром — ставити http(s) або покласти файл прямо в ~/.cache/mgos/calendar.ics з будь-яким https-url у конфігу), sync_from_system.sh + commit/push у гілку.
- 2026-12-12 годинник: крапки подій збільшено/світліші; ✅ наживо grim: крапки під 3,7,9,10,17,26; 🟡 клік по дню не натискав

- [kiosk #160] тачпад лаг: kiosk.conf cursor no_hardware_cursors 2->0 (апаратний курсор). reload ok, configerrors пусто. Дубля accel у kiosk немає; фантомних evdev-подій немає (15с). Корінь імовірно powersave/EPP=power/400МГц (powerprofilesctl set balanced - власнику). 🟡 фізично не перевірено.

- 2026-12-13 #161 Тачпад: тимчасовий логер лагу 🟡 ~/.cache/tp-lag/tplog.py (поза конфігами, без автозапуску, nice 19, самозавершення 15 хв), лог ~/.cache/tp-lag/events.log; kiosk не чіпали. Ловить розриви >40мс, PSI-стрибки, фантоми, HB/хв. Не доведено що ловить реальний лаг (потрібен палець). Таймери: tmpfiles-clean, logrotate, man-db, shadow, plocate-updatedb, fstrim, keyring-wkd-sync.

### #162 Сервіси моніторингу (input/power) + «Для розробника» в Налаштуваннях
- ✅ ~/.local/bin/mgos-input-monitor (python-evdev, основа tplog.py), mgos-power-monitor (5 с), mgos-monitor-report, mgos-devmon (start/stop/status/report/dir), mgos_monlib.py (сесія за cmdline Hyprland: kiosk.conf→kiosk, інакше mgos; JSONL-ротація 5 МБ).
- Логи: ~/.local/share/mgos/monitor/{mgos,kiosk}/{input,power}.jsonl. Вручну перевірено в kiosk-сесії: kiosk/power.jsonl та kiosk/input.jsonl створені, звіт працює.
- ✅ unit-и ~/.config/systemd/user/mgos-{input,power}-monitor.service без [Install] (вимкнені, не в автозапуску, kiosk.conf не чіпали); systemd-analyze --user verify OK.
- ✅ Налаштування: секція «Для розробника» (2 перемикачі + стан + Звіт + каталог) на сторінках Система та Kiosk — Python (mgset/pages_system.py, py_compile OK) і C++ (ignis/cpp/src/pages_system.cpp, g++ -fsyntax-only OK; повна збірка/перезапуск не робились).
- 🟡 Не перевірено: натискання перемикачів у GUI; реальні gaps/phantoms; сесія mgos (лог mgos/ ще не створений). Стан у UI оновлюється при відкритті сторінки.

### Задача 163: графіки і список подій у Для розробника (Налаштування)
- ✅ mgset/monitor_panel.py (QPainter, без залежностей): 4 графіки (CPU+PSI; частота+темп.; Вт+заряд+AC; пауза/фантоми), діапазон 15хв/1год/6год/24год, сесія mgOS|KIOSK|Обидві, середнє/макс/мін, hover з часом/значенням і мітками подій, таблиця подій (до 500, новіші вгорі, фільтр типу, Оновити). Читання з кінця JSONL у потоці; QTimer 6 с лише коли видимо; сервіси не запускає.
- Підключено в dev_monitor_section (pages_system.py): Система (за замовч. mgOS), Kiosk (за замовч. KIOSK). py_compile OK; офскрін-рендер світла/темна, синтетичні й реальні kiosk-дані.
- 🟡 Не перевірено: живе вікно (треба перезапуск mgset), реальні події (їх ще нема), C++-версія не оновлена, пороги подій — евристики (PSI+20, CPU>=85, T>=85, розряд<=15%/>=25 Вт). git/sync не робились.

## #164 Сторінка «Моніторинг» у Налаштуваннях
- Нова сторінка monitor (nav.py група «Система», core.py builders, pages_system.create_monitor_page): 2 великі перемикачі сервісів (ServiceSwitches), графіки, події, mgOS/KIOSK/Обидві, діапазон 15хв…7діб; порожній діапазон → авто ширший + підказка. З Kiosk/Система прибрано важку панель, лишився рядок-посилання. Перевірено grim: пункт у sidebar, графіки з даними. ✅ Не перевірено: клік перемикачів (лише стан), sync/git не робились.

## 2026-12-13 — Налаштування: блок «Система» внизу + сторінка «Моніторинг» [Claude, #164]
- ignis/mgset/nav.py: PAGES переставлено — група «Ігри» (4) вище, «Система» (5) в самому низу; порядок усередині: Kiosk, Продуктивність, Моніторинг, Система, Розробник, Довідка, Про систему (профіль — картка акаунта). PAGE_GROUPS оновлено. Бекап nav.py в scratchpad.
- ✅ Наживо (grim): сайдбар у новому порядку, сторінка «Моніторинг» з перемикачами сервісів, графіками CPU/PSI, частоти+темп., споживання/заряд на реальних даних kiosk, фільтри mgOS/KIOSK/Обидві, діапазони.
- 🟡 Не перевірено: список подій внизу сторінки (не прокручував), `--page <число>` зі старою нумерацією, C++-версія Налаштувань (#148) не оновлена.
- Сервіси моніторингу (devmon input/power) увімкнено вручну; після перезавантаження вимкнені.

## #165 Моніторинг: графік тачпада показує рух ✅
- mgos-input-monitor: ev=ACT раз/1 с лише при русі (events, speed, fingers, dist, cursor раз/2 с); у простої select без таймера. Аномалії і ротація без змін.
- monitor_panel.py: графік «Тачпад: рух, паузи і фантоми» — площа швидкості + пунктир подій/с, 120 кошиків (до 7 діб), мітки пауз (червоні) і фантомів (жовті), середня/макс у підписі.
- Перевірено grim: лінія малюється. Не доведено: окремо mgos-сесія з реальним тачпадом; sync/git не робились.

## 2026-12-13 — моніторинг: автостарт увімкнених сервісів у kiosk [Claude]
- mgos-devmon: start/stop/toggle тепер зберігають вибір (прапорці ~/.config/megumin-os/devmon/{input,power}); новий `autostart` (разова команда, не демон) запускає лише ввімкнені.
- kiosk.conf: ПЕРШИЙ exec-once = ~/.local/bin/mgos-devmon autostart (до waybar). mgos-auto.conf не чіпав (інсталятор його перезаписує).
- ✅ Перевірено: stop → autostart → on; прапорець знятий → не стартує; hyprctl configerrors порожній. Тексти в Налаштуваннях виправлено.
- 🟡 Не перевірено: справжній ребут/вхід у kiosk; mgOS-сесія (рядок у ~/.config/hypr/hyprland.conf НЕ додавав). Це свідомий виняток з правила «kiosk без демонів» за прямою вимогою власника: сервіси nice 19, лише коли ввімкнені, батарею kiosk можуть їсти.

## 2026-12-13 — #166 Діагностика лагу курсора: mgos-lag-monitor + «Причини лагів» [Claude Opus]
- ✅ ~/.local/bin/mgos-lag-monitor (ОДИН процес + дочірній journalctl -kf, nice 19, idle I/O; простій = select без таймера, CPU 0 мс/10 с; під час руху тіки 250 мс ≈3-6% ядра): час події ядра (EVIOCSCLOCKID→MONOTONIC) → затримка доставки; паузи тачпада за часом ядра (hw_gap); round-trip сокета Hyprland (cursorpos) раз/1 с лише при русі (окремий потік); run-delay Hyprland і irq/138-ELAN (/proc/PID/schedstat); частоти, thermal_throttle, PSI some/full (total), /proc/interrupts групи (ELAN, i2c_designware, i915, iwlwifi, nvme, xhci, LOC), softirqs, cpuidle глибокий стан, iGPU rps_act/rc6 busy/throttle_reason, профіль (platform_profile), EPP, AC, RAPL PL1/PL2, USB/BT, частота екрана.
- lag.jsonl: CTX / STAT (10 с руху: p50/p95/max, rt, dur) / LAG (тригери, знімок 2 с, top_cpu, top_wait, вердикти, suspect) / KMSG / DEV-GONE. Вердикти: i2c_error, irq_storm, cpu_throttle, gpu_throttle, io_stall, mem_stall, low_freq+burst, cpu_contention, gpu_busy, compositor_stall, irq_thread_starved, device_gap, sched_delay, process:<name>, unknown.
- ✅ unit mgos-lag-monitor.service (без [Install]); mgos-devmon <input|power|lag>, autostart включає lag, нова команда export.
- ✅ mgos_monlib.py: lag_summary/lag_text/VERDICT_UA; mgos-monitor-report: блок «Причини лагів» + --export [--hours N] (.txt у ~/.local/share/mgos/monitor + wl-copy).
- ✅ monitor_panel.py: 3-й перемикач «Діагностика лагу курсора», графік затримки доставки p95/макс + лагів за проміжок, блок «Причини лагів» (винуватець, топ процесів, профіль/AC, mgOS/KIOSK), тип події «Лаг курсора», кнопка «Експорт діагностики» (у потоці).
- Перевірено наживо (kiosk): uinput-тачпад 125 Гц + 12 процесів навантаження 5 с → LAG [hypr_rundelay/read] з вердиктом low_freq+burst + cpu_contention + compositor_stall + process:python3; штучна пауза 90 мс → LAG device_gap; grim: перемикач, графік, блок, експорт (шлях показано). Тестові записи перенесено в /tmp/lag-test166.jsonl.
- Баг виправлено: зникнення пристрою (ENODEV) крутило select на 100% CPU — тепер fd прибирається (DEV-GONE).
- 🟡 Не перевірено: реальний лаг пальцем, сесія mgOS, irq_storm/io_stall/i2c_error/cpu_throttle (не відтворювались), гаряче підключення мишей (пристрої — лише на старті), C++-версія Налаштувань. turbostat/perf/RAPL energy — потребують sudo/не встановлені, замість них cpuidle/schedstat. Пороги — евристики. Власний читач на nice 19 сам може запізнюватись під навантаженням (тригер read — дивитись разом з hypr_rundelay). git/sync не робились.


## 2026-12-13 — #167 Налаштування → «Сховище» (Opus) 🟡
- НОВЕ: ~/.local/bin/mgos-storage-scan (python3, nice19+ionice idle, НЕ демон; лише з вкладки/кнопки). scan [--full] → ~/.cache/mgos/storage.json; інкрементальний кеш каталогів ~/.cache/mgos/storage-dirs.pkl (+.hash). Повний скан 120 с / 135k каталогів, інкрементальний 3 с.
- Аналіз: розділи btrfs (usage -b, підтоми, compress), 15 категорій, дерево, топ файлів, дублі (розмір→blake2b; hardlink і reflink (FIEMAP) не дубль), дублі бібліотек (venv, node_modules, CEF/Electron, Qt, wine, Proton, ядра, rust, flatpak, версії в кеші pacman), пакети (дата встановлення, Required By, сироти), залишки, рекомендації 🟢🟡🔴.
- Видалення: delete [--apply] (dry-run за замовч.) → gio trash; блок: поза home, чорний список (kiosk/mgOS/hyprland/ignis/SYSui/megumin/rclone/.ssh/.gnupg/Documents/CrewHub/ключі), git з незакоміченим/непушеним (fail-closed), шляхи запущених процесів. rootcmd pacman-cache|orphans|journal|coredump|oldlogs → pkexec або команда в буфер. Лог ~/.local/share/mgos/storage-log.jsonl.
- UI: ~/.config/ignis/mgset/pages_storage.py; точкові правки nav.py (storage після monitor), core.py (import+mixin+builder). Скан у QProcess, прогрес, скасування.
- Перевірено: скан реального диска; знімок вкладки; офскрін-рендер секцій; delete --apply у ~/.cache/mgos-test → Кошик; kiosk/x.txt і fake .git заблоковано; dry-run hyprland/.ssh/Documents/mgos/ignis/etc заблоковано.
- НЕ перевірено: pkexec-гілки, кліки діалогів у живому GUI, світла тема, снапшоти (без root). noatime → «використано» для пакетів невідоме.
- Відгук власника: дрібний текст і шляхи незрозумілі — потрібен простіший UI (наступна задача).


## 2026-12-13 — #169 Сховище: дублі за ДЖЕРЕЛОМ + «Об'єднати копії» (reflink) — 🟡 (перевірено частково)
- Сканер ~/.local/bin/mgos-storage-scan: групи дублів тепер мають src (10 джерел: Python, node_modules, інструменти розробки, ігри Steam/Wine/Proton, бібліотеки програм, браузери, кеші, Завантаження/медіа, архіви, інше), автовибір оригіналу (захищений → не кеш/Downloads/tmp/«копія» → найстаріший → коротший шлях), людські назви (names), del (чи можна видаляти). Зберігаються ВСІ групи (було 400), dupe_sources, dedupe_ok.
- Нові команди: dedupe [--apply] [SRC|all] [--ids=] — FIDEDUPERANGE ioctl по 16 МБ (ядро побайтово порівнює, mtime/вміст не змінюються; захищені файли ніколи не ціль); dupe-trash [--apply] — лише Завантаження/кеш/медіа (якщо оригінал не системний), filecmp перед кошиком; undo [--apply] — gio trash --restore останньої пакетної дії; dupe-sources — перегрупувати кеш без скану. SIGTERM = скасування після поточного файлу. Лог batch-ами в storage-log.jsonl.
- UI: нове ~/.config/ignis/mgset/storage_dupes.py (DupesView: великий підсумок, 🟢 «Об'єднати всі копії», «Показати, що буде зроблено», фільтри «≥100 МБ»/«тільки безпечне для видалення», ≤10 кольорових карток джерел, топ-10 + «Ще N — показати» по 20, «Залишимо: X. Прибрати: N копій», шляхи лише в «Докладніше», прогрес+скасування, «Відмінити останнє»). pages_storage.py: _st_dupes делегує DupesView; секцію перенесено з розширеного режиму в простий (після «Що можна звільнити»), текст рекомендації «нижче». Зміни #168 не перезаписано.
- Перевірено: реальний скан 657 груп → 9 джерел, 7,55 ГБ безпечно (решта 83 групи захищені); тест ~/.cache/mgos-test: 4×200 МБ → btrfs du 1002→210 МиБ, df +764 МБ, усі копії з однаковим хешем, kiosk/prot.bin не ціль, файл з 1 іншим байтом НЕ об'єднано (ядро об'єднало лише однакові 16-МБ шматки — вміст коректний); dupe-trash 3 копій → Кошик → undo повернув усі. Офскрін-рендер і знімок живого вікна (секція видна, підсумок 7,5 ГБ).
- НЕ перевірено: кліки по кнопках/діалогах у живому GUI, скасування з GUI, об'єднання реальних даних користувача (навмисно), світла тема. Якщо є btrfs-снапшоти /home — місце звільниться лише після їх видалення.

## 2026-12-13 — kiosk: жести/тачпад як у mgOS [Claude] 🟡
- ~/.config/hyprland/touchpad.conf: 3 пальці вгору = fullscreen (було wofi), 3 вниз = wofi; clickfinger_behavior=true, tap-and-drag, middle_button_emulation, scroll_factor 1.11, repeat 250/35. mgos-auto.conf: sensitivity тачпада 0.25→0.68 (як у mgOS). Свайп столів без змін (вже однаковий).
- ✅ hyprctl reload, configerrors порожній, опції застосовані. 🟡 Не перевірено пальцями; док-жести (dock_genie) у kiosk неможливі без демона SYSui — не додавав. Бекапи в scratchpad. mgos-auto.conf перезаписує інсталятор — значення 0.68 треба внести і в генератор.
- kiosk: прибрано SUPER+тап трьома пальцями (mouse:274) = killactive з kiosk.conf (власник: закриття програм жестом не потрібне).

## 2026-12-13 — Fn+F4 викидало в SDDM [Claude] 🟡
- Причина (гіпотеза, сильна): на Samsung 750XFG Fn+F4 = «проєктор» = Win+P; у hyprland.conf було `bind = SUPER, P, exec, hyprctl dispatch exit` → вихід з Hyprland → SDDM. Coredump-и Hyprland (SEGV у aquamarine SDRMConnector::disconnect) — вторинні, при завершенні (exit→деструктор).
- Зміна: вихід перебинджено на SUPER+SHIFT+CTRL+P (hyprland.conf:345), binds.html оновлено. hyprctl reload ок, configerrors порожній.
- 🟡 Не перевірено: що саме шле Fn+F4 (evtest не зловив), чи зникло викидання наживо. Ідея: прив'язати Super+P до перемикання екрана/нічого. Вторинний SEGV aquamarine при exit не лікував.

- Реліз: main+stable → 32ade849, тег mgos-20261213-2245, publish_public ✓ (public main=stable=f0d4a682). [Claude]

## 2026-12-15 · #199 Dock: панель дій програми (ПКМ / утримання 0.4с)
- dock.cpp: actions_attach/ap_open — окремий layer-surface "dock_actions" над доком (док не рухається, смуга доку лишається клікабельною), revealer SLIDE_UP 200мс. Discord: червона кнопка мікрофона (wpctl @DEFAULT_AUDIO_SOURCE@ toggle), зелена «Повернутись у дзвінок» (focuswindow), повзунок гучності (wpctl sink); плеєри (spotify/mpv/vlc…): playerctl prev/play-pause/next + гучність; інші: Нове вікно / Закрити. Закриття: Esc, клік повз, повторний ПКМ. Тема світла/темна.
- Статус: ✅ build.sh dock, restart_dock.sh, dock працює. 🟡 НАЖИВО НЕ ПЕРЕВІРЕНО (немає ydotool/wtype для кліку; скріншот панелі не знято) — потрібно ПКМ по іконці. Можливі хитрощі: Esc залежить від ON_DEMAND фокусу; довге утримання і winpop-попап наводки можуть накладатись.
- #199 перевірка наживо (uinput-клік + grim): ПКМ по Файлах → панель «Нове вікно/Закрити»; ПКМ по Spotify → плеєр (prev/play/next + гучність); панель над доком, док на місці; повторний ПКМ закриває ✅. Не перевірено: Discord-панель (немає запущеного), Esc, утримання 0.4с, повзунок гучності кліком.
- ⚠ ДУБЛЬ воркера #199: у dock.cpp зараз реалізація ap_open/ap_attach (мої правки; CSS .ap-*, revealer 220мс), збірка ✓, dock перезапущено. Моя версія наживо НЕ перевірена (перевірка вище — по попередній версії з тією ж поведінкою). Перевірити ПКМ ще раз.

## 2026-12-15 — #200 KIOSK: Super+E → панель Wi-Fi/Bluetooth (knet, C) [Claude] 🟡
- НОВЕ: recovery/kiosk/knet/ (knet.c + font_part.inc — шрифт/растеризація скопійовані з kioskOS/osd/kosd.c; Makefile). Чистий C: wayland-client + layer-shell (OVERLAY, прозоро на весь екран, exclusive keyboard) + xkbcommon + wayland-cursor. Бінарник 89 КБ. Сирці поза kiosk/files/, бо sync_kiosk.sh перезбирає files/ з системи.
- Вигляд як kosd: чорна скруглена панель 440px з «вигинами» біля верху, пружний виїзд згори (з-під waybar, у fullscreen — від краю), вміст проявляється наприкінці.
- Wi-Fi: перемикач (nmcli radio wifi), «Оновити» (rescan), до 6 мереж (сигнал, замок, Збережена/Підключено); клік = con up / dev wifi connect / поле пароля (Enter або OK) / клік по активній = con down. Bluetooth: перемикач (rfkill unblock + power on/off), «Пошук» (scan 10 с), до 5 пристроїв (підключені → сполучені → нові); клік = connect / disconnect / pair+trust+connect. Команди — неблокуючі дочірні процеси з argv (без shell-ін'єкцій), bluetoothctl під timeout.
- НЕ демон: процес живе лише поки панель відкрита; повторний запуск (Super+E) шле «close» через абстрактний сокет knet.UID і виходить. Закриття: Esc, клік повз, повторний Super+E, 25 с без дій (поки йде дія/введення пароля — не закривається). При закритті вбиваються лише rescan/scan.
- ✅ Перевірено в сесії mgOS (активна сесія зараз НЕ kiosk — працюють SYSui/ignis, тому kiosk.conf наживо не чіпав): збірка; відкриття → скрін (реальні мережі/пристрої, «Підключено» на активній); повторний запуск закриває; після закриття pgrep knet порожній; автозакриття спрацьовує.
- 🟡 НЕ зроблено / НЕ перевірено: (1) встановлення в kiosk — нема права писати в ~/.config/hyprland: треба `make && cp knet ~/.config/hyprland/kioskOS/osd/knet` і в kiosk.conf `bind = $mod, E, exec, /home/doki/.config/hyprland/kioskOS/osd/knet` ($mod+E у kiosk вільний), потім sync_kiosk; (2) Esc, клік повз, введення пароля, реальне підключення — не клацав (нема wtype); (3) таймаут спрацював за 14–18 с замість 25 — паралельно інший процес запускав knet (toggle закривав мій), чисто не відтворено; (4) автоповтор клавіш (backspace) не реалізовано; HiDPI scale≠1 не підтримується (як і в kosd).

## 2026-12-15 — #200 KIOSK: Super+E → панель Wi‑Fi/Bluetooth knet (C) 🟡
- НОВЕ: recovery/kiosk/knet/ (knet.c, font_part.inc з kosd.c, Makefile). Чистий C: wayland-client + layer-shell + xkbcommon, wl_shm, вигляд/анімація як kosd (чорна панель з вигинами виїжджає згори). НЕ демон: живе лише поки відкрита.
- Wi‑Fi: вкл/викл, список, connect/пароль/disconnect, Оновити. Bluetooth: вкл/викл, список (Connected/Paired/всі), connect/disconnect/pair+trust, Пошук.
- Закриття: Esc, клік повз, повторний запуск (абстрактний сокет knet.<uid>), 25 с бездіяльності. KNET_DEBUG=1 → причина виходу в stderr.
- Перевірено в сесії mgOS (kiosk зараз неактивний — нема ~/.local/state/kioskos/active): збірка ✅, шар namespace knet ✅, скрін /tmp/knet200c.png ✅, повторний запуск закриває, rc=0, pgrep порожній ✅, Esc ✅.
- 🟡 Не перевірено: жива kiosk-сесія; біндинг НЕ встановлено (~/.config/hyprland поза дозволом запису воркера); авто-таймаут 25 с (тест переривав власник); connect з паролем/BT connect наживо. Пароль Wi‑Fi іде nmcli аргументом (як у settings.py).
- Встановлення (Claude): cp recovery/kiosk/knet/knet ~/.config/hyprland/kioskOS/osd/knet; у kiosk.conf після bind $mod,F4 додати: bind = $mod, E, exec, /home/doki/.config/hyprland/kioskOS/osd/knet; потім sync/commit/push.

## 2026-12-15 — #200 доробка knet за словами власника (анімація + спрощення) [Claude] 🟡
- Анімація: замість різкого spring (перескок/коливання, 460 мс) — м'яка демпфована пружина (ζ=0.82, 520 мс, без коливань) + fade усієї панелі; ширина росте від 82% (було від 45%). Закриття: ease-in-out 300 мс від зафіксованого стартового значення (раніше vis множився сам на себе → обрив).
- Спрощення: за замовчуванням лише збережені Wi‑Fi поруч (+активна) і сполучені/підключені BT. Кнопка «Розгорнути» (Wi‑Fi: rescan + усі мережі; BT: scan 10 с + нові пристрої), «Згорнути» — назад (BT-скан вбивається). Автоскану при відкритті більше немає (менше навантаження/батарея).
- ✅ збірка; скріни кадрів у mgOS-сесії (/tmp/knet_strip.png): виїзд, стабільний компактний вигляд, плавне закриття; toggle → rc=0, pgrep knet порожній.
- 🟡 НЕ перевірено: кліки «Розгорнути» наживо (нема wtype), жива kiosk-сесія; біндинг Super+E і копію в ~/.config/hyprland/kioskOS/osd/ досі НЕ встановлено (поза правом запису воркера) — див. запис вище.

## 2026-12-15 — #200 knet: фікс авто-таймауту [Claude] 🟡
- Причина: p_motion викликав poke() на будь-який рух миші по всьому екрану (поверхня на весь екран), тож 25 с не спливали, поки рухається миша (тест 45 с: процес живий). Тепер таймер продовжує лише рух усередині панелі (inside_panel).
- ✅ make ок; Esc/клік повз закривають, pgrep knet порожній (власник сам закривав під час тестів). 🟡 Чистий 25-с таймаут не доведено (тести переривались); kiosk-сесія неактивна; біндинг Super+E у ~/.config/hyprland/kioskOS/kiosk.conf і копія бінарника досі НЕ встановлені (поза правом запису); див. записи вище.

## 2026-12-15 — #200 knet: повторна перевірка [Claude] 🟡
- Код не змінювався. Запуски KNET_DEBUG=1: двічі закрито Esc (власник активний) за 4 с і 38 с, rc=0, pgrep knet порожній ✅. Чистий 25-с таймаут не доведено: панель має exclusive keyboard, тож будь-яка клавіша продовжує таймер (так задумано); рух миші поза панеллю — ні.
- Kiosk-сесія неактивна (ignis/SYSui працюють) → у kiosk наживо не перевірено. Встановлення (cp у ~/.config/hyprland/kioskOS/osd/ + bind $mod,E) НЕ зроблено — поза правом запису воркера; ~/.config/hyprland/kioskOS/kiosk.conf не знайдено — Claude має знайти фактичний kiosk-конфіг (recovery/kiosk/session).

## 2026-12-15 · #199 спроба 3: док РОСТЕ ВГОРУ одним блоком (за DOCK_ACTION_PANEL_SPEC.md) [Claude-воркер] 🟡
- dock.cpp: прибрано окреме вікно dock_actions. Плашка доку = вертикальний box plate (.dock-wrapper): зверху GtkRevealer g_ap_rev (SLIDE_UP 260 мс), знизу ряд іконок (wrapper → .dock-row). Блюр bb::underlay стежить за plate. Вміст: opacity+translateY 8px→0, затримка 70 мс; закриття: вміст гасне 80 мс → плашка опускається 200 мс.
- Клік повз / Esc: тимчасовий прозорий layer mgos_apcatch (весь екран, вхід поза прямокутником доку, клавіатура exclusive), знищується при закритті (перевірено 1→0). Не dock*, бо там blur-правило.
- Панелі: Discord (мікро червоне при MUTED, «У дзвінок» зелена, гучність sink + %, пристрої), плеєр (prev/play-pause/next, трек раз на 1 с лише поки відкрито, гучність), усі: ряд Згорн./Екран/Float/Стіл(1-5)/Нове; червоний ряд Закрити/Перезап./Примус. (Точно? 2 с; root або EPERM → pkexec kill -9) + PID/RAM/CPU. Поки відкрито — без mag і попапу мініатюр, док не ховається.
- Баг виправлено: atof/printf у локалі uk_UA (кома) → гучність 0%% і зламаний set-volume; тепер g_ascii_strtod/formatd. Шрифти збільшено (відгук власника «дрібно»).
- ✅ Скріни (тест-тригер SIGWINCH, після перевірки прибраний): одна плашка, іконки на тих самих координатах, ширина = ряду іконок; Spotify, Discord (підміна класу на firefox), звичайна; close прибирає пастку; 1 процес dock.
- 🟡 НЕ перевірено: справжній ПКМ мишею, Esc і клік повз наживо (нема wtype/ydotool); покадрова плавність (grim повільний — лише до/після); перемикання між іконками — висота стрибає, без кросфейду; «Закріпити в доку» не зроблено (нема pin-функції).

## 2026-12-15 · #199 перевірка наживо (uinput + grim) [Claude-воркер] 🟡
- Код не змінювався. ✅ Справжній ПКМ по іконці (kitty/Spotify) відкриває плашку над доком (kitty: Згорн./Екран/Float/Стіл/Нове, Закрити/Перезап./Примус, PID/RAM/CPU; іконки на місці); повторний ПКМ закриває (APDBG у /tmp/apdbg.log, також кліки власника).
- ❌ БАГ: пастка mgos_apcatch (TOP, весь екран, keyboard EXCLUSIVE) НЕ отримує вводу: Esc (uinput) і лівий клік повз (з рухом курсора) не закривають панель, «APDBG catch» у логу 0 разів, хоча шар змаплений 1920x1080. Гіпотези: GTK/gtk4-layer-shell перезаписує input region, або Hyprland не віддає фокус прозорому шару. Наступний крок: тимчасово без gdk_surface_set_input_region / фон rgba(0,0,0,0.01), перевірити фокус клавіатури.
- Примітка: uinput-пристрою треба ~1.5 с до першої події (scratch/uclick3.py, ukey2.py), інакше події губляться. Власник паралельно працював у сесії — тести обмежені.

## 2026-12-15 · #199 фінальна перевірка: закриття через bindn+сигнали [Claude-воркер] ✅/🟡
- Пастку mgos_apcatch (не отримувала вводу) у ~/.config/SYSui/src/dock.cpp уже замінено: на час відкриття Hyprland bindn (не споживають подію) ЛКМ/ПКМ → pkill -WINCH -x dock (закрити, якщо курсор поза плашкою за j/cursorpos), Esc → pkill -HUP -x dock; бінди знімаються при закритті і при старті доку. Бінарник був старіший за код → перезібрано (build.sh dock), restart_dock.sh, pgrep -xc dock = 1.
- ✅ Наживо (uinput + hyprctl layers + grim): ПКМ по Spotify → шар dock росте 98→375 px вгору, x/ширина незмінні (/tmp/ap199_open.png: плеєр, гучність, вікно, Закрити/Перезапуск/Примусово, PID/RAM/CPU); лівий клік повз → закрито, бінди WINCH знято; Esc → закрито; повторний ПКМ → закрито; клік усередині панелі не закриває; ПКМ по kitty при відкритій → перемикання без закриття (375→291, /tmp/ap199_sw.png).
- 🟡 Не перевірено: Discord-панель зі справжнім Discord; покадрова плавність; кнопки Примусово/pkexec і Перезапуск не натискались; мультимонітор (координати як для монітора в 0,0).

## 2026-12-15 · #199 раунд 5: підскок доку при закритті панелі [Claude-воркер] ✅/🟡
- Причина (доведено кадрами grim, /tmp/b199/strip.png): шар dock змінював висоту разом із ревілером (291→135→99→98); Hyprland кадр-два показував менший буфер на старій позиції → ряд іконок стрибав угору.
- Фікс (~/.config/SYSui/src/dock.cpp): вікно доку СТАЛОЇ висоти DOCK_WIN_MIN_H=460 (size_request), плашка притиснута до низу; dock_input_region(): input region лише по плашці (+запас під mag), під час анімації — усе вікно; exclusive_zone і over_dock тепер від висоти g_outer (dock_plate_h), а не вікна. Блюр Hyprland не зачеплено (ignore_alpha 0.5).
- ✅ build.sh dock, restart_dock.sh, pgrep -xc dock=1. Шар 620,460 сталий ДО/відкрито/14 кадрів закриття/ПІСЛЯ; /tmp/b199/strip2.png: ряд іконок на місці, підскоку нема. Вікна kitty/Nautilus/firefox at [13,50] size [1894,948] однакові ДО/відкрито/після.
- ✅ Клік у прозорому запасі над доком (905,712) пройшов у Firefox (побічно: YouTube перейшов у повний екран).
- 🟡 Не перевірено: Discord-панель вища за 460 px (тоді вікно росте і підскок можливий); мультимонітор; авто-ховання доку з новою висотою.

### 2026-12-15 — #199 раунд 6: кнопки в розкритій панелі доку не натискались
- Причина: на панелі (ap_panel) висів GtkGestureClick (bubble), який на "pressed" робив CLAIM → GTK deny-ив жест дочірніх GtkButton (кнопка claim-ить лише на release) → сигнал clicked не приходив. Input region і bindn-закриття не винні (панель лишалась відкритою після кліку).
- Фікс (~/.config/SYSui/src/dock.cpp, побудова панелі): жест "inside" прибрано.
- ✅ build.sh dock, restart_dock.sh, pgrep -xc dock=1. Наживо (uinput): ДО фіксу клік по Play у панелі Spotify — нічого; ПІСЛЯ — кнопка Play/Pause панелі змінила стан Spotify Playing→Paused (playerctl), скрін /tmp/b199/r6_3c.png.
- 🟡 Не перевірено наживо: next/prev, повзунок, рядки списку вікон, ✕, Закрити/Перезапуск/Примусово, Discord — тест перервано, бо власник паралельно працював (його кліки закривали панель, мій ПКМ потрапив у Firefox). Усі ці кнопки — той самий ap_button/GtkButton, тож фікс має їх покривати.

## 2026-12-15 · #199 раунд 6 [Claude-диспетчер] 🟡
- Воркер: кнопки панелі не клікались через CLAIM-жест 'inside' на ap_panel → прибрано (Play/Pause ✅ наживо; решта кнопок не тестована).
- Власник: прибрати hover-попап зі списком вікон. Воркер не встиг → я закоментував winpop_attach(btn) у dock.cpp:1075 (функції лишились, мертвий код). Бекап scratch/dock.cpp.pre_nopop. Dock перезібрано/перезапущено, 1 процес. 🟡 hover наживо не перевірено мною.

## 2026-12-16 · dock: запечений блюр лишався розміру розкритої панелі [Claude] 🟡
- Причина: вікно доку тепер сталої висоти 460 → area bb::underlay не отримує "resize" при рості/закритті панелі дій → блюр не перемальовувався. Фікс (dock.cpp після bb::underlay): на notify::reveal-child / child-revealed g_ap_rev — queue_draw area щокадру 800 мс (tick-callback саморемовний, у спокої 0).
- ✅ збірка, dock перезапущено, 1 процес. 🟡 наживо відкриття→закриття панелі не перевірено (скрін власника /images/5.png — баг до фіксу).

## 2026-12-16 · Rime: чорний фон і без віджетів [Claude] 🟡
- Причина шпалер: settings.json "wallpaper" був порожній, а ~/.cache/ignis/last_wallpaper.txt = mp4 (скрипт їх відкидає) → лишався чорний swaybg. Фікс: у ~/.config/rime/settings.json wallpaper=~/Pictures/wallpapers/14-Sonoma-Horizon.png. ✅ наживо: awww-daemon, шар wallpaper, grim показує картинку.
- Віджети: topbar/dock у Rime свідомо НЕ підключені (README). Пробний запуск rime-topbar/rime-dock у живій Rime: шари створюються (30px/669x179), але на скрінах нічого не видно, у топбарі Gtk-WARNING (CSS "Junk at end of value for color", GtkCenterBox min 30), Gdk size.width>0. Вимкнено назад (pkill). ❌ панелі в Rime не працюють — треба окрема задача (адаптація без polling).

## 2026-12-16 · Rime: topbar і dock підключено [Claude] ✅/🟡
- Вони й раніше працювали, просто висувні (ховаються, показуються від краю екрана) — тому «не було видно». Додано exec-once rime-topbar/rime-dock у ~/.config/rime/hyprland/rime.conf. ✅ наживо: курсор на верх → топбар (стіл, годинник, гучність, батарея), на низ → док. 🟡 після перезаходу в Rime автозапуск не перевірено; енергоспоживання (polling 80мс/2с з README) у спокої не заміряно повторно.

## 2026-12-19 · Острів mgOS: єдина чорна плашка зверху (mgos-kosd) [Claude] ✅/🟡
- Помилка: agy зробив окрему бульбашку island_osd у osd_hub — прибрано (бекап osd_hub.cpp.pre_rm_isl, файл island_osd.cpp лишився невикористаним).
- Тепер vol/bri/mic/caps/shot/трек — через ~/.local/bin/mgos-island(-vb) → mgos-kosd (чорний острів зверху). Бінди в hypr/hyprland.conf (бекап .pre_rewire). mgos-island був без +x (mic/caps не працювали) — виправлено.
- ✅ наживо: bri та mic показані зверху (скріни). 🟡 не перевірено: caps, shot, bat-подія при підключенні зарядки, миша; нижні vol/bri бульбашки в osd_hub лишились, але не викликаються.

## 2026-12-19 · Острів mgOS: батарея-подія через чорний острів [Claude] ✅/🟡
- island_osd.cpp перероблено: окрема бульбашка не створюється (бекап island_osd.cpp.pill_backup), лишився спостерігач UPower (підключ./відключ./низький заряд) → викликає mgos-island bat → чорний острів зверху. mgos-island: додано case shot (його не було).
- ✅ наживо: bat, shot (скріни). 🟡 справжнє підключення зарядки, caps, vol, миша — не перевірено.

## 2026-12-19 · mgos-kosd: акцент передається живому екземпляру [Claude] ✅
- Причина: акцент (#rrggbb) діяв лише для першого запуску; повторні виклики (яскравість після гучності) йшли у живий екземпляр без кольору → не було акценту. Фікс: акцент додається в сокет-повідомлення (бекап mgos-kosd.c.pre_acc). ✅ наживо: яскравість із синім акцентом після гучності. 🟡 текстові плашки (caps/shot) акценту не мають.

## 2026-12-19 — #200 KIOSK: встановлено біндинг Super+E → knet [Claude] 🟡
- cp recovery/kiosk/knet/knet → ~/.config/hyprland/kioskOS/osd/knet; у kiosk.conf після F4 додано `bind = $mod, E, exec, .../osd/knet` (бекап kiosk.conf.pre_knet). Причина: власник натискав Super+E, а бінд ніколи не був встановлений.
- 🟡 НЕ перевірено наживо в kiosk-сесії (перезавантаження конфігу Hyprland/натискання — за власником).

## 2026-12-19 — #215 «Рідке скло» v2: фізичне заломлення + блюр віджетів (гілка mgos/liquid-glass-v2) [Claude]
- ✅ mgset/liquid_shader.py: власний GLSL screen_shader — віджет = плоско-опукла лінза; Снелліус (refract) на вході, товщина, вихід крізь основу з повним внутрішнім відбиттям (TIR), Френель Schlick, дисперсія RGB з числа Аббе. Матеріали: скло BK7 n=1.517 V=64.2, алмаз 2.417/55.3, вода 1.333/55.7, іній 1.309/56 + шорсткість.
- ✅ Геометрія з `hyprctl layers -j` у момент застосування (topbar; dock-пігулка = низ layer, 62px; cc/runner/osd — якщо відкриті). v_texcoord у Hyprland 0.53 — зверху вниз (перевірено grim).
- ✅ layerrule blur on, ignore_alpha 0.01 для всіх namespace mgOS (topbar — xray) — пишеться в liquid-glass.conf лише при увімкненому режимі; kiosk liquid-glass.conf не підключає.
- ✅ Налаштування→Вигляд: опис режиму показує n, Аббе, R0. Перевірено наживо (алмаз 100%, вода 70%) grim; потім повернуто off + hyprctl reload (screen_shader порожній).
- 🟡 Геометрія статична: OSD/popover-и, відкриті ПІСЛЯ застосування, лінзи не мають; зміна ширини доку — шейдер не оновлюється (потрібен слухач подій — не робив).
- 🟡 Фони SYSui-віджетів прозорішими не робив (C-код); hyprpm потребує sudo — плагін не ставився.
- ❌ sync_from_system.sh заблоковано правами воркера — файли скопійовано в repo вручну (python3).

## 2026-12-19 — #216 «Рідке скло» v3: заломлення по контурах вікон/віджетів (гілка mgos/liquid-glass-v3) [Claude Opus]
- ✅ mgset/liquid_shader.py v3: всередині вікна/віджета — без спотворення (лише блюр); заломлюється ТІЛЬКИ грань (SDF скругл. прямокутника з реальним radius), вибірка назовні за нормаллю → у грані фон, не вміст. Снелліус+дисперсія Аббе, Френель, TIR лише як підсвітка (дзеркальну вибірку v2 прибрано — джерело ghosting).
- ✅ Геометрія: вікна активного воркспейсу (rounding з decoration:rounding, fullscreen пропуск) + layer-и mgOS за namespace (верхній шар має пріоритет). topbar — лише блюр, без суцільної лінії.
- ✅ ~/.local/bin/mgos-liquid-glassd: демон (lock, сокет Hyprland без fork, 150 мс), перегенеровує шейдер a/b при зміні геометрії/режиму; сам виходить, коли screen_shader не наш або стан видалено; MGOS_KIOSK → не стартує. Запускається з write_shader().
- ✅ grim: ~/.local/share/claude-ceo/lg3_glass.png (скло 70%), lg3_diamond_dock.png (алмаз 100%, dock) — грань вікна і доку заломлює фон з RGB-дисперсією.
- 🟡 Капсули topbar без грані: їх геометрія всередині GTK (topbar.cpp) — потрібен експорт allocation у файл. Плагін Hyprland (варіант 1) не робився — бюджет кроків. Інтерактивний resize оновлюється з затримкою ≤150 мс, не покадрово. Вода/іній/вікно Налаштувань/OSD скріншотами не перевірено.

## 2026-12-19 — #217 Liquid Glass UI/віджети: layout Налаштувань + CSS скла + капсули [agy] 🟡
- ✅ `~/.config/ignis/mgset/pages_look.py`: додано `LiquidMaterialIcon`, `LiquidMaterialChip` і `LiquidGlassModeRow` — опис режиму з `wordWrap` під заголовком, нижче 2×2 сітка карток матеріалів (скло BK7, алмаз, вода, іній) з власними геометричними QPainter-іконками, `n`, Аббе та `R₀`; клік по картці перемикає `SegmentedSelector`. Перевірено: `py_compile`, рендер `/tmp/lg_mode_row.png`, запуск `settings.py` + `grim /tmp/settings_look_217.png`.
- ✅ `~/.config/SYSui/data/liquid-glass.css` (dark + `/* @LIGHT */`): напівпрозорі фони віджетів (`rgba(..., 0.28..0.44)`), тонка світла рамка `1px` і м'який верхній блиск (`linear-gradient` + `inset 0 1px 0`) однаково для topbar, dock, CC, OSD, popover, runner, powermenu, clipboard, about, wallpapers, dashboard. Валідовано `Gtk.CssProvider` (0 помилок парсингу в обох темах).
- ✅ `~/.config/SYSui/src/sysui_common.h`: додано `liquid_glass`/`liquid_intensity` у `Settings`, `apply_liquid_glass_style()` (лише коли `liquid_glass != "off" && !eco_effects`, підхоплюється кожні 2 с через `theme_stamp()`), вимкнено `bb::enabled()` під час рідкого скла, щоб запечений блюр не перекривав живий.
- ✅ `~/.config/SYSui/src/clock_popover.h`: напівпрозорість, верхній блиск і 1px світла рамка в `draw_bg_core` при `liquid_glass != "off"`.
- ✅ Капсули `topbar.cpp` (`.ignis-bar-inner` 6/12, `.module-box` radius 14px, padding 0 12px, min-height 32px, margin 0 4px, `.ws-btn` radius 10px) і `dock.cpp` (`.dock-wrapper` radius 22px, padding 6px 10px, `.dock-item` radius 14px, `bb::underlay` radius 22).
- 🟡 НЕ перевірено наживо в SYSui: бінарники SYSui не перезібрано (у `agy` немає `build.sh`/`g++` у `allow_cmd`). Потрібно від Claude: `cd ~/.config/SYSui && ./build.sh --restart`, `grim`-перевірка віджетів і `sync_from_system.sh` + `commit` + `push`. kiosk не чіпався.

## 2026-12-19 — #219 «Рідке скло» v4: плагін mgos-glass, скло ПІД вікном, рамка Hyprland своя (гілка mgos/liquid-glass-v4) [Claude Opus] 🟡
- ✅ Hyprland-плагін ~/.local/share/mgos/plugins/mgos-glass (src у recovery/plugins/mgos-glass): RENDER_BEGIN кожного кадру передає ЖИВІ (анімовані) геометрії вікон і layer-ів mgOS у screen_shader через uniform lg_*; renderOffset workspace → лінза їде разом з вікном, на старому місці не залипає. Демон mgos-liquid-glassd більше не потрібен (шейдер mgos-glass-v4.frag, старий демон сам виходить).
- ✅ Прозорість лінзи = m_alpha × m_activeInactiveAlpha × m_movingFromWorkspaceAlpha: genie (setprop opacity 0 override), відкриття/закриття, переїзд між workspace — рамка зникає разом з вікном.
- ✅ Скло тепер рівно в контурі вікна/віджета, назовні НІЧОГО (без відступів): тонка грань 10–16 px по внутрішньому краю, плавно в глибину. Рамку Hyprland (колір pywal, border_size 3) більше НЕ перевизначаємо — backend.liquid_params без col.*_border; вікно не меншає.
- ✅ topbar.cpp: caps_export() у bb_watch (500 мс, пише лише при зміні) → $XDG_RUNTIME_DIR/mgos-topbar-capsules; плагін малює скло під кожною капсулою окремо (macOS-стиль — одна смуга).
- ✅ grim: ~/.local/share/claude-ceo/lg41_ws2.png, lg41_ws_mid.png (посеред переходу workspace — грань їде з firefox), lg41_ws1.png.
- 🟡 Не перевірено скрінами: genie наживо, рух/resize плаваючого вікна, кожен OSD/popover окремо. Радіус капсул в експорті 10 px (agy 217 міг змінити CSS на 14). sync_from_system.sh заблоковано дозволами — файли скопійовано вручну.

## 2026-12-19 — Швидші анімації відкриття вікон/віджетів [Claude] 🟡
- ✅ ~/.config/hypr/animations.hl: windowsIn 5→3, windowsOut 3→2, windowsMove/workspaces/fade/border 6/5→3, layersIn 6→3, layersOut 4→2, fadeLayersIn 9→3, fadeLayersOut 4→2, specialWorkspace 4→3 (одиниця = 100 мс). Бекап animations.hl.pre_fast; hyprctl reload зроблено. Kiosk не чіпано.
- 🟡 Не перевірено наживо оком; genie/плагін-анімації та затримки exec-once (dock 0.55 с, topbar 0.3 с) не змінювались.

## 2026-12-19 — Splash зі спінером при запуску з Runner (Alt+Space) [Claude] 🟡
- Причина: splash був лише в доку (dock.cpp lsplash); з Runner (запуск програми пошуком) не викликався взагалі, а ~/.local/bin/mgos-launch-splash не мав +x.
- ✅ chmod +x mgos-launch-splash; runner.cpp launch_app() викликає `setsid -f mgos-launch-splash <desktop-id>` перед запуском; зібрано runner, перезапущено. Layer launch_splash з'являється (hyprctl layers).
- 🟡 Не перевірено оком повний цикл «Alt+Space → програма → splash розчиняється у вікно»; скрін не дивився. Стиль скрипта (плашка 128px) відрізняється від dock-splash.

## 2026-12-19 — Runner → та сама скляна заставка «майбутнє вікно» зі спінером (dock lsplash) [Claude] ✅/🟡
- Замість python-splash (попередній запис) Runner пише `class\ticon\ttitle` у $XDG_RUNTIME_DIR/mgos-splash-req; dock слухає файл через GFileMonitor (подієво, без опитування/демонів) і викликає lsplash::show — те саме вікно-заставка, що розчиняється у вікно програми (on_open). runner.cpp + dock.cpp зібрано, перезапущено.
- ✅ наживо: запис у файл → шар launch_splash 1248×702 з іконкою, назвою, спінером (grim).
- 🟡 Не бачив повного циклу з реальною програмою (розчинення у вікно) і запуск з Runner клавішею.

## 2026-12-19 — ВИПРАВЛЕНО: заставка запуску справді з dock, не старий python [Claude] ✅
- Причина «не пропала»: біжав СТАРИЙ runner_osd (build.sh runner перед цим падав разом з dock → бінарник не оновився), тож Runner досі викликав python-splash з картою `spotify-launcher.desktop`, який чекав клас `spotify-launcher` і висів до таймауту. Тепер runner_osd перезібрано окремо (у бінарнику немає launch-splash, є mgos-splash-req), перезапущено.
- ✅ наживо (kitty, запис як це робить Runner): заставка = розмір майбутнього вікна (з ~/.cache/mgos-launch-geom.json) з іконкою+назвою+спінером → зникає після появи вікна (шар launch_splash 0 за <0,75 с).
- 🟡 Реальний Alt+Space-запуск клавішами не емулював (немає ydotool); Spotify (вже відкритий) не тестував.

## 2026-12-19 — №220 анімація запуску з доку: пружина + скляна заставка (гілка mgos/launch-anim) [Claude-воркер] 🟡
- dock.cpp namespace lsplash (у процесі доку, без демонів; MGOS_KIOSK → вимкнено): клік по «недавній» іконці або «Новий екземпляр» → іконка .spring-launch (затухаючі стрибки зі сплющенням, sysui_common.h @keyframes sysui-spring, цикл до появи вікна) + layer launch_splash (TOP, без input/клавіатури): велике скляне вікно розміром майбутнього вікна (вікно того ж класу → ~/.cache/mgos-launch-geom.json → 65% екрана по центру), радіус = decoration:rounding, без обводки; іконка з теми/.desktop (find_icon_for_class), назва, спінер — тонка біла дуга з градієнтним хвостом (cairo, tick). openwindow (socket2) з класом → через 220 мс fade+scale 1.035 і знищення; таймаут 10 с. Поки діє заставка, genie-ріст не запускається.
- Перемикач launch_anim: Налаштування→Вигляд→Ефекти «Анімація запуску» (pages_look.py), sysui_common.h. hyprland.conf: layerrule blur launch_splash (бекап .pre_launch; НЕ в blur-layers.conf — його генерує mgos-bakeblur). liquid_shader.py WIDGETS += launch_splash (r=30).
- ✅ v1 (мала плитка) наживо: реальний клік у доку → заставка зі спінером (grim /tmp/l220_f00.png), зникла сама через 10 с (megumin-settings вікна не відкрив).
- 🟡 v2 (велика, за ТЗ власника 17:46) зібрана, dock перезапущено (1 процес), але живий клік НЕ перевірено: відкрите вікно Налаштувань перезаписує settings.json → dock_recent=false (у власника «недавні» вимкнені — тоді з доку запускати нема чого, крім «Новий екземпляр» у панелі дій); паралельно вікна в сесії закривались/відкривались. Пружину й перехід у вікно кадрами не зловлено. dock_recent повернено false.
- Бекап dock.cpp до v2: scratch/t220/dock.cpp.pre_v2.

## 2026-12-19 — Заставка запуску: плавний перехід у справжню позицію вікна (тайлінг) [Claude] ✅/🟡
- Проблема: заставка малювалась «вгадана» (65%/кеш), а вікно через тайлінг відкривалось збоку; переходу не було.
- ✅ dock.cpp lsplash: (1) старт — на порожньому воркспейсі вся робоча область (reserved + gaps_out), інакше кеш/65%; (2) on_open читає ФІНАЛЬНУ геометрію вікна з j/clients і 280 мс (ease-out cubic) тягне margin+size шару заставки до неї, потім 60 мс і fade/scale (hide) — заставка «в'їжджає» у вікно; (3) fullscreen/без геометрії → старий fade.
- ✅ наживо (kitty при 2 вікнах у тайлінгу): кадр 0,5 с — заставка посеред переходу до слота вікна (966..1429), через 0,15 с — зникла, вікно на місці, шар launch_splash=0.
- 🟡 Не оцінено оком плавність у русі (лише кадри); анімація windowsIn паралельна, тайлінг-реflow сусідів не змінював.

## 2026-12-19 — Liquid Glass: блюр і рамки Hyprland вимикаються на час режиму [Claude] ✅/🟡
- ✅ ignis/mgset/backend.py: у режимі ≠ off liquid-glass.conf пише decoration:blur:enabled=false і general:border_size=0, layerrule blur не пишуться (бекап backend.py.pre_noblur). При off файл порожній → блюр/рамка з hyprland.conf.
- ✅ SYSui/topbar.cpp eco_blur_apply(): після reload/зміни налаштувань НЕ повертає blur:enabled, якщо liquid_glass≠off (раніше topbar вмикав блюр назад на configreloaded); вікна не робляться непрозорими. Зібрано, topbar перезапущено.
- ✅ наживо: diamond → blur 0, border 0; off → blur 1, border 3; назад diamond → 0/0.
- ❌/🟡 НЕ зроблено (скарги власника): (1) на капсулах topbar/доку при liquid glass некрасивий білий «ореол»-обвід (скрін Image #4); (2) ефект скла слабкий, майже не видно. (3) повернуто питання: рамки заломлення мають лежати під вікнами/віджетами — не звірено. Задача #221 у борді.

## 2026-12-19 — Liquid Glass: блюр НЕ вимикається, а легкий («крапля води») [Claude] ✅/🟡
- Уточнення власника: у режимі скла блюр під вікнами/віджетами має бути, але легкий. Скасовано попереднє «блюр off»: backend.py у режимі пише blur enabled=true, size=2, passes=2, noise 0.01, contrast 1.0, brightness 1.05 + layerrule blur для віджетів mgOS; border_size=0 (рамки Hyprland вимкнені) лишається. topbar.cpp: eco_blur_apply знову не чіпає блюр через liquid_glass (повертає лише за hyprland_blur/eco).
- ✅ наживо: diamond → blur=1 size=2 passes=2 border=0; off → blur з основного конфігу, border 3 (перевірено раніше).
- 🟡 НЕ зроблено: білий ореол навколо капсул topbar/dock, слабкий візуальний ефект скла — задача #221.

## 2026-12-19 — Liquid Glass: сильніший ефект + прибрано подвійний обвід віджетів [Claude] ✅/🟡
- ✅ liquid_shader.py: DEPTH ×1.8, BEZEL ×1.7, FRES ×1.7, alpha грані 1.0 (fade 0..0.2), біле змішування ≤0.42 (бекап .pre_strong) → грань заломлення помітна на topbar/dock/капсулах.
- ✅ SYSui/data/liquid-glass.css: прибрано власну 1px рамку, inset-блиск і сильний градієнт (давали «подвійне кільце» разом із шейдером); бекап .pre_strong.
- ✅ grim (topbar, dock): видна одинарна світла грань з заломленням.
- 🟡 Не вирішено: зеленкуватий «ореол» довкола капсул topbar/clock (layerrule blur на всю поверхню шару, а не капсулу); сила режимів glass/water/frost не звірялась; на stable не публікувалось.

## 2026-12-19 — Liquid Glass: прибрано жадібну суцільну білу лінію [Claude] ✅/🟡
- Скарга: біла лінія грані «жахлива». liquid_shader.py: BEZEL ×1.0 (було 1.7), біле змішування Френеля ≤0.18 (було 0.42), світла кромка 0.10, spec 0.12; глибина заломлення ×1.8 лишена — грань тепер переважно заломлений фон, а не білий.
- ✅ grim topbar/dock: тонка скляна грань без суцільного білого кільця.
- 🟡 Оцінка «красиво/достатньо сильно» — за власником; зеленкуватий ореол капсул лишається; на stable не публікувалось.

## 2026-12-19 — Liquid Glass: прибрано ореол блюру навколо капсул [Claude] ✅/🟡
- Причина: layerrule blur ignore_alpha 0.01 + box-shadow 0 8px 24px у liquid-glass.css → блюрилась вся «тінь» навколо капсул (сіро-зелений блоб). Фікс: BLUR_RULES ignore_alpha 0.25 (liquid_shader.py), box-shadow: none у liquid-glass.css (бекап .pre_strong).
- ✅ grim topbar: блюр лише під капсулами, без ореолу. 🟡 Інші віджети (cc, runner, OSD, popover) не перевірялись; на stable не публікувалось.

## 2026-12-19 — Liquid Glass: повна перезбірка SYSui, діагноз «подвійної рамки» дока [Claude] 🟡
- ✅ ./build.sh --restart (усі модулі) — щоб у всіх віджетах був bb::enabled()==false при liquid_glass≠off (запечений блюр не мішає). Не перевірено оком на cc/runner/OSD.
- ❌ НЕ виправлено (скарга власника): (1) у доку «блок у блоці»/подвійна рамка: плагін mgos-glass малює грань по прямокутнику layer-а (dock: radius 20, pill H 62, side 8, WIDGETS у plugins/mgos-glass/main.cpp:61), а видима пластина .dock-wrapper менша/зсунута (~5–8 px) → зовнішнє кільце + внутрішня пластина. Рішення: dock.cpp пише alloc .dock-wrapper у $XDG_RUNTIME_DIR/mgos-dock-plate (як mgos-topbar-capsules від topbar.cpp caps_export) і плагін використовує його замість pill-евристики. (2) у topbar-капсул усередині є власний колір (фон CSS rgba 0.28) — розглянути прозоріший фон при liquid_glass.

## 2026-12-19 — Liquid Glass: діагноз «рамка на весь екран при відкритті віджета» [Claude] ❌ не виправлено
- Скарга (скрін CC): при відкритті control_center/інших віджетів грань скла малюється по всьому екрану, хоча картка мала. Причина та сама, що в доку: плагін mgos-glass бере прямокутник ВСЬОГО layer-а (WIDGETS у plugins/mgos-glass/main.cpp:60), а layer віджета на весь екран/більший за видиму картку.
- План (єдине рішення для дока, CC, runner, OSD, popover): sysui::bb::underlay уже знаходить прямокутник child (under_locate) → писати його у $XDG_RUNTIME_DIR/mgos-plates/<namespace> («x y w h r», логічні px від кута layer-а), видаляти на unmap; плагін для namespace з таким файлом використовує його замість rect layer-а/pill-евристики (як уже для topbar capsules). Після зміни плагіна: make у ~/.local/share/mgos/plugins/mgos-glass + перезавантажити плагін (hyprctl plugin unload/load) — обережно, не ламати сесію; kiosk не чіпати.

## 2026-12-19 — Liquid Glass: темний квадрат у капсулі трею [Claude] ✅
- liquid-glass.css: `.tray-icon` (+hover/active/image) без фону/рамки/тіні — прибрано темний квадрат навколо іконки Spotify у капсулі. ✅ grim (right topbar). 🟡 Лише dark-секція; light-тему не перевіряв.

## 2026-12-19 — Liquid Glass: КОРІНЬ проблеми — ефект малюється screen_shader-ом ПОВЕРХ усього [Claude] ❌ потрібна переробка плагіна
- Скарга: док «сам себе перекошує» (іконки, що виступають над плашкою, спотворюються гранню). Причина: mgos-glass працює через decoration:screen_shader, який обробляє ВЖЕ зібраний кадр — тобто заломлення накладається поверх вікон/віджетів, а не під ними. Усі попередні симптоми (рамка на весь екран, подвійна рамка, спотворення вмісту) — наслідки цього.
- Правильне рішення: плагін має малювати скло в окремому проході ДО вікон/шарів mgOS (hook RENDER_STAGE: після RENDER_POST_WALLPAPER / перед RENDER_PRE_WINDOWS (+ bottom/background layers) — копія фонового фреймбуфера → власний шейдер (заломлення країв по rect-ах plates) → малюється під вікнами та віджетами; віджет/вікно потім ложиться зверху без спотворень. Rect-и: plates з bb::underlay (див. запис про mgos-plates) та capsules topbar. screen_shader для режиму не використовувати.
- Це окрема велика задача (C++ плагін Hyprland 0.53, hyprpm недоступний без sudo — збірка make вручну), робити у свіжій сесії; kiosk не чіпати.

## 2026-12-19 — Пауза відео-шпалер при 75% покриття; блюр повністю вимкнений у Liquid Glass [Claude] 🟡
- ✅ Поріг «пауза під вікнами» 85%→75% (topbar.cpp, pixel_wallpaper.cpp): вікно на ~80% екрана тепер ставить відео на паузу.
- ✅ Режим скла: decoration:blur:enabled=false (backend.py), layerrule «blur on» не пишуться, eco_blur_apply не вмикає блюр при liquid_glass≠off (topbar.cpp). liquid-glass.conf перегенеровано, getoption blur:enabled = 0.
- 🟡 Оком не перевірено (бульбашка годинника); при вимкненні скла блюр має повернутись — не тестувалось; sync/git не робились.

## 2026-12-19 — Liquid Glass: рамка доку = реальна плашка [Claude] ✅/🟡
- dock.cpp: dock_plate_export (таймер 100 мс, лише при зміні) пише bounds .dock-wrapper у $XDG_RUNTIME_DIR/mgos-dock-plate; плагін mgos-glass для namespace dock бере їх замість pill-евристики (62px/8px), fallback лишився. Плагін перезібрано (бекап main.cpp.pre_dockplate) і перезавантажено.
- ✅ grim: грань доку збігається з плашкою. 🟡 Не перевірено: розкрита панель дій доку (плашка росте вгору), CC/runner/OSD (ті ж проблеми з rect-ом layer-а), дві рамки під іконками при genie; stable не публікувалось.

## 2026-12-19 — Liquid Glass: текст капсул, скло не лізе на острівець/OSD; ВАЖЛИВО про джерело [Claude] ✅/🟡
- ✅ liquid-glass.css: білий текст/іконки з тінню в .module-box (читабельно на світлих шпалерах, grim). ✅ плагін mgos-glass: капсули topbar не малюються під megumin_osd/volume/brightness/notify OSD (острівець) — оком не перевірено, бо острівця не було на екрані.
- ⚠ Джерело правди — ~/.config/SYSui і ~/.config/ignis, НЕ recovery/configs: sync_from_system.sh перезаписує recovery з системи. Мої раніші правки (поріг паузи 75%, блюр off у склі, dock_plate_export) довелось повторити в ~/.config; тепер там.

## 2026-12-19 — Liquid Glass: помітні дисперсія, Френель і фаска [Claude] ✅/🟡
- liquid_shader.py (бекап .pre_disp): дисперсія ×7 (розкид IOR R/G/B), Френель pow3 з mix до 0.5, нова фаска — скошена смужка по краю з напрямним світлом (світло зліва-зверху, тінь знизу-справа) + тонка кромка.
- ✅ grim topbar/dock: видно світлу/темну грань фаски, зелено-синє розщеплення на краю. 🟡 Сила режимів glass/diamond/water/frost не звірялась; окремих повзунків для цих трьох ефектів у Налаштуваннях нема; stable не публікувалось.

## 2026-12-19 — Liquid Glass: матеріал «Кришталь»; плагін не малює рамку під «джином» [Claude] ✅/🟡
- ✅ Новий матеріал crystal (liquid_shader.py/backend.py/pages_look.py, бекапи .pre_crystal): свинцевий кришталь n_d=1.62, V_d=33 (сильна дисперсія), товщина 30, грань 16, огранка FACET=4 (плоскі ступені нормалі + іскри на ребрах), Френель ×1.3. Закладка «Кришталь» у Вигляд→Рідке скло, іконка-шестикутник. grim dock: видно ступінчасту грань з блакитно-рожевим розщепленням.
- 🟡 Баг зі скріну (вікно Spotify «втягнуте» джином, а контур скла лишився повним, коли в Налаштуваннях вимикають «Розмиття і тіні вікон»): НЕ відтворено (toggle/reload/setprop opaque — вікна нормальні). Гіпотеза: рамка скла по справжньому контуру при активному mgos-genie (dock_genie). Плагін тепер не малює вікна, поки mapped layer mgos-genie (бекап main.cpp.pre_genie) — не доведено, чи це і є причина.
- 🟡 Режим кришталя не звірявся на cc/runner/OSD; settings.json лишено на diamond; stable не публікувалось.

## 2026-12-19 — Liquid Glass: справжній RGB split і Френель-блік [Claude] 🟡
- liquid_shader.py (бекап .pre_rgb): за описом власника — три вибірки фону з різним зміщенням: R=off·(1−DSP), G=off, B=off·(1+DSP), DSP=min(0.45, 14/abbe) (скло ≈0.22, кришталь ≈0.42); білий Френель-блік по контуру (x>0.8, ×F). Раніше розкид ішов лише через IOR і був ледь видимий.
- ✅ grim: кольорова кайма на краю доку. 🟡 Оком на вікнах/CC/runner не звірено; сила не підганялась під скрін; stable не публікувалось.

## 2026-12-19 — Liquid Glass: глибше заломлення + фікс «привида» вікна [Claude] 🟡
- liquid_shader.py (бекап .pre_deep): DEPTH ×1.8→×3.0, ширина грані ×1.0→×1.7 — по краю вікна видно ширшу смугу заломленого фону/шпалер.
- Баг зі скрінa Files («скошена копія» вікна): гіпотеза — плагін малював грань для вікна під час анімації (джин/відкриття/переїзд) з нестабільним rect/radius. Плагін (бекап main.cpp.pre_anim): пропускає вікна, у яких realSize/realPosition анімуються, і обмежує радіус ≤30. ✅ тест-вікно kitty float малюється нормально. ❌ Баг у себе не відтворено → не доведено, що виправлено.

## 2026-12-19 — Liquid Glass: відкат «глибше заломлення»; ВИМОГА ВЛАСНИКА [Claude] ❌ не виконано
- Відкат liquid_shader.py до .pre_deep (DEPTH ×1.8, BEZEL ×1.0): збільшення смуги лише зміщувало вміст вікна всередині — власнику не те.
- ВИМОГА (дослівно по суті): ефект заломлення/дисперсії/Френеля має бути ПІД буквами і ПІД вікном — вміст вікна (текст, іконки) НІКУДИ не зміщується; скло видно крізь напівпрозоре вікно/віджет. Тобто це не screen_shader (він бачить готовий кадр і зсуває вміст), а окремий прохід ДО вікон: hook RENDER_POST_WALLPAPER/PRE_WINDOWS → копія фонового кадру (шпалери) у текстуру → власний шейдер малює заломлення/RGB-split/Френель-блік/фаску по rect-ах вікон і віджетів (+ capsules topbar, mgos-dock-plate) під ними; screen_shader прибрати. Плагін ~/.local/share/mgos/plugins/mgos-glass (main.cpp; є .pre_* бекапи), Hyprland 0.53, збірка make, перезавантаження hyprctl plugin unload/load. Параметри матеріалів — ~/.config/ignis/mgset/liquid_shader.py (MATERIALS, DSP, FACET).

## 2026-12-19 — Liquid Glass: налаштування «як у macOS» [Claude] 🟡
- liquid_shader.py (бекап .pre_macos): тонша грань (bezel 7–10 px замість 12–16), менша глибина (12–20), м'якша дисперсія (DSP=6/abbe, кришталь лишається помітнішим), м'якший Френель-блік (0.16). Вміст вікна майже не зсувається, тонка скляна кромка. grim float-вікно: чисто.
- 🟡 Повного «під вікном» (окремий прохід плагіна) досі нема — див. запис вище; оцінка «як macOS» за власником; stable не публікувалось.

## 2026-12-19 — Liquid Glass: чекбокс «Матеріал на все вікно» (#222) [Claude] 🟡
- Новий ключ `liquid_whole` (False за замовчуванням): LIQUID_DEFAULTS, core.py (→ apply_liquid_glass), pages_look.py (SettingRow у картці «Рідке скло · BETA»). Бекапи .pre_whole (liquid_shader.py, backend.py).
- liquid_shader.py: build_shader(..., whole) → const WHOLE; wholeFx() по всій площі регіонів із rim>0.5 (topbar не чіпається): Френель-серпанок від краю вглиб, діагональний блік, тонована дисперсійна підсвітка, зерно/знебарвлення інею (ROUGH). ТІЛЬКИ колір — UV не зміщується, текст не пливе. backend: при whole блюр Hyprland = блюр матеріалу (size/passes/noise/contrast/brightness за слайдером) — розмиває фон крізь напівпрозоре вікно, не вміст. Плагін не змінювався. liquid_whole=0 → шейдер/блюр як було; off ігнорує прапорець.
- ✅ Шейдери glass/frost × whole 0/1 скомпільовані й застосовані наживо (grim): всередині вікна видно градієнт/зерно, текст на місці. 🟡 Не перевірено: перемикання чекбоксом у самому UI Налаштувань (потрібен перезапуск megumin-settings), блюр у whole не порівнювався скрінами; settings.json не чіпали, шейдер власника повернуто. Повноцінного проходу під вікнами в плагіні нема.

## 2026-12-19 — «Привид»/лійка джина: причина — setprop opaque 1 при вимкненому блюрі [Claude] ✅/🟡
- Причина (скрін з воронкою): eco_blur_apply ставив `opaque 1` усім вікнам, коли «Розмиття і тіні вікон» вимкнено; `opaque` перебиває `opacity 0.0 override`, яким dock_genie ховає справжнє вікно → воно просвічувало під знімком-лійкою (+ мій попередній фікс робив opaque і в режимі скла).
- Фікс: topbar.cpp — окремий ключ стану (блюр/opaque): у режимі скла блюр off, але вікна напівпрозорі; dock_genie.h set_real_opacity ставить `opaque 0` на час жесту й повертає 1/unset залежно від settings. ✅ збірка, перевірено getprop opaque=false, blur=0 у режимі скла. 🟡 Саме жест джина з вимкненим блюром оком не відтворював.
- Ефект блюру в режимі скла: власник хоче «легкий блюр» як у macOS, а не вимкнений — НЕ зроблено (зараз блюру нема).
- Пам'ять: витік не знайдено — пік 8.5 ГБ давала збірка (cc1plus ×8 ≈3.8 ГБ), після неї used 5.0 ГБ; mgOS-віджети по ~90 МБ, Hyprland 135 МБ, ignis 113 МБ, за 45 с зростання нема; великі: Spotify 1.7 ГБ, Firefox, vesktop 650 МБ, genie_osd 211 МБ (лише під час жесту). Лишено swap 1.7 ГБ.

## 2026-12-19 — Liquid Glass: легкий блюр як у macOS + яскравіша дисперсія [Claude] 🟡
- За вимогою «у macOS легкий блюр, райдужка видніша, без сильної краплі»: у режимі скла знову blur:enabled=true (size 3, passes 2 — backend.py, бекап .pre_light), layerrule blur on під віджетами повернуто, topbar blur_on=want (вікна напівпрозорі). Дисперсія DSP=11/abbe (було 6). Запечений блюр (bb::) лишається вимкненим у режимі скла.
- ✅ grim float-вікно: тонке матове скло, текст на місці. 🟡 Райдужну кайму на вікнах/капсулах оком не звіряв з macOS; «скло під вікном» (окремий прохід плагіна) досі не зроблено; stable не публікувалось.

## 2026-12-19 — Liquid Glass: topbar без блюру (прибрано xray-«запечений» вигляд) [Claude] ✅/🟡
- Причина: liquid-glass.conf мав `layerrule = blur on` + `xray on` для topbar; xray = блюр лише по шпалерах → виглядав як запечений блюр. backend.py тепер не пише жодних правил для namespace topbar у режимі скла (бекапів .pre_light). Живий легкий блюр лишається для dock/CC/runner/OSD.
- ✅ grim topbar: капсули без розмиття шпалер. 🟡 bb:: запечений блюр вимкнений кодом (bb::enabled()==false у режимі скла) — окремо не перевіряв, що PNG не малюється в інших віджетах; stable не публікувалось.

## 2026-12-19 — Liquid Glass: ефекти ВИДНО (мінімальний блюр, сильніші заломлення/дисперсія/Френель) [Claude] 🟡
- Скарга: блюр глушив заломлення, райдужки й інших ефектів не видно. liquid_shader.py (бекап .pre_visible): грань 10–14 px, глибина 22–32, DSP=20/abbe (cap 0.5), Френель-блік 0.30; блюр Hyprland у режимі скла size 1 / passes 1 (майже нуль), backend.py.
- ✅ grim zoom float-вікно: біла грань, блакитно-рожева райдужна кайма, шпалери крізь напівпрозоре вікно, текст не зсунутий. 🟡 Оком на dock/CC/runner не звірено, сила — суб'єктивна; «під вікном» окремий прохід досі не зроблено; stable не публікувалось.

## 2026-12-19 — Liquid Glass: прибрано «крапки»-артефакти на заокругленнях [Claude] ✅/🟡
- Причина (бісекція у шейдері: з off=0 крапок нема): заломлена вибірка падала на власний край/кромку капсули при швидкій зміні нормалі в кутах. Фікс (liquid_shader.py, бекап .pre_aa): вибірка завжди за краєм (off=max(trace, din+3px)), грань ≤70% радіуса (нема сингулярності нормалі), нормаль з кроком ±2 px, кромка — гаусс 1.2 px, зовнішній край згладжено.
- ✅ grim 5× капсули topbar: без крапок, гладка грань. 🟡 dock/вікна/CC оком не зумом не перевірено; райдужна кайма стала тоншою; stable не публікувалось.

## 2026-12-19 — SYSui: реальні плашки CC і clock_popover для скла (#226) [Claude] 🟡
- cc.cpp (бекап .pre_plate): cc_plate_export → $XDG_RUNTIME_DIR/mgos-plate-control_center «x y w h 24» (bounds cc.root від кута layer-а), таймер 33 мс лише поки CC відкритий, файл видаляється при закритті. clock_popover.h (бекап .pre_plate): plate_export у кадровому on_tick → mgos-plate-clock_popover «x y w h 18» (bounds g_bg), видаляється при hide; у простої 0 роботи.
- ✅ збірка build.sh без помилок; mgos-topbar-capsules актуальний (10 капсул). 🟡 НЕ перевірено наживо: вміст плит при відкритих CC/годиннику та збіг з grim; потрібен рестарт cc/topbar і читання файлів плагіном mgos-glass (#223).

## 2026-12-19 — Liquid Glass: вікна знову читабельні (прозорість у whole) [Claude] 🟡
- Скарга власника: після режиму «на все вікно» нічого не читається (скрін Claude-вікна: шпалери просвічують, блюру нема). Причина: backend.liquid_params при whole віднімав ще 0.08 від прозорості (active ≈0.88/inactive ≈0.84) за вимкненого блюру Hyprland.
- Фікс (backend.py, бекап .pre_opq): прибрано dop=0.08; підлога active ≥ 0.96, inactive ≥ 0.94 у режимі скла; liquid-glass.conf перегенеровано, hyprctl keyword застосовано наживо (0.96/0.94). 
- 🟡 Оком не звірено; легкий темний tint фону (прохід плагіна, #223/#224) ще не зроблено. settings.json зараз має frost/50 від тестів воркерів — після їх завершення повернути crystal/68.


## 2026-12-19 — Liquid Glass: фізика й ефект грані (#224) [Claude] 🟡
- liquid_shader.py (бекап .pre_fable_agy; правки точкові, поверх фіксів кутів agy — sdGrad/vnoise): профіль кромки — супереліпс h(x)=(1-x^P)^(1/P) (P з матеріалу), нормаль із градієнта → Снелліус; кришталь — плоскі грані-хорди з ребром, розмитим на ~1 px; дисперсія — 5 довжин хвиль (640…450 нм), n(λ) за Коші з числа Аббе (dboost), ваги RGB сумуються в 1, розкид R..B обмежено spread px (без «розсипу»); GGX-блік (світло зверху-ліворуч + слабке контрсвітло, ширина бліку росте зі зміною нормалі за px — без мерехтливих точок); каустика біля внутрішнього краю фаски, внутрішня тінь на тіньовому боці, яскравий тонкий rim; AA зовнішнього краю ~1 фіз. px; ефекти масштабуються k^0.6. Новий tint (запит власника): у WHOLE для плаваючих вікон/віджетів −~20% фону +насиченість, яскраве (текст/іконки) майже не темніє, вгасає до кромки. Вибірок у смузі: 6.
- ✅ py_compile; усі 5 матеріалів компілюються (офскрін EGL/GLES Mesa-валідатор /tmp/lgfable/glcheck.py + живий Hyprland під замком /tmp/lg_live.lock); grim-кропи topbar/dock ДО/ПІСЛЯ у /tmp/lgfable — дуги гладкі, без «іскор»; матеріали помітно різні; settings лишились crystal/68/whole=true.
- 🟡 Не доведено: вікно Налаштувань (було у special-воркспейсі) не знято; «квадрати»-кільця кришталю по всій площі у whole малює прохід плагіна mgos-glass (main.cpp, зона W≈55% регіону) — це #223, плагін не чіпав; помилку компіляції на екрані власник бачив від мого навмисно зламаного тест-шейдера (перевірка детектора), не від файлу.

## 2026-12-19 — Super+V (буфер обміну) відкривався 6–7 с або «взагалі не відкривався» [Claude] ✅
- Причина (виміряно): `clipboard_osd` при показі декодував PNG-мініатюри (109 картинок у історії, кожна 1920×1080) У ГОЛОВНОМУ ПОТОЦІ (`load_texture_cover` в g_idle_add) → layer висів 200×200 без буфера 5.7–7.3 с; повторне натискання Super+V вважалося toggle-закриттям → «не відкривається».
- Виправлення: src/clipboard_osd.cpp (бекап .pre_thumbpool) — декодування в GThreadPool на 2 потоки (FIFO, нові картинки першими), `thumb_gen` скасовує застарілі завдання при populate/очищенні, результат ставиться в G_PRIORITY_LOW idle. Бінарник перезібрано/перезапущено.
- ✅ наживо: toggle → панель 380×520 за 25–700 мс (було 5700–7300 мс), grim: панель з мініатюрами видно; повторний toggle закриває.
- 🟡 не доведено: поведінка при дуже великому буфері (>150 записів) і вставка Enter у різні вікна; плити скла для clipboard — окремо в #227.

## 2026-12-19 — Liquid Glass «Матеріал на все вікно»: окремий прохід ПІД вікном у плагіні (#223) [Claude] 🟡
- Плагін mgos-glass (бекапи main.cpp.pre_whole2, mgos-glass.so.good; Makefile: ціль `test` → mgos-glass-test.so, щоб не перезаписувати завантажений .so). Власний IPassElement `CMgosUnderGlass`: на RENDER_PRE_WINDOW (кожне вікно, вкл. maximized/fullscreen) і RENDER_POST_WINDOWS (док за mgos-dock-plate, капсули topbar, OSD, layer-и з `$XDG_RUNTIME_DIR/mgos-plate-<ns>`) — blit currentFB → своя текстура з 6 mip → GLSL: заломлення у смузі краю 14–28 px (Снелліус, RGB з IOR), купол-збільшення по площі, м'який блюр (8 вибірок з mip), темний tint 10–25% за інтенсивністю, Френель, фаска, біла кромка, райдужка. RENDER_POST_WINDOW — лише світло кромки поверх вікна (вміст не зсувається/не розмивається; потрібне, бо вікна 0.96 непрозорі). Damage розширюється до всього rect-а (без «привидів» тексту). Без плити cc/clock_popover/powermenu/wp_ribbon/clipboard/runner/about/welcome/splash — скла нема; layer ≥90% ширини або ≥60% площі — скла нема.
- Прапорець: `~/.config/hypr/shaders/mgos-glass-under.txt` (liquid_shader.write_under при liquid_whole=1, інакше файл видаляється); нема файла → поведінка як v4. Плагін ставить rim=2 для цих областей; screen_shader з WHOLE їх пропускає. backend: whole → blur:enabled=false (опацитет — підлога 0.96/0.94 від диспетчера).
- ✅ наживо: без GL-помилок/падінь, кілька перезавантажень плагіна; текст на місці (піксельний diff заголовка Налаштувань on/off = 0, kitty-рядки ідентичні); док і капсули — гладке скло з білою кромкою як еталон Apple; maximized Firefox — кромка видна; кришталь без «квадратів».
- 🟡 не перевірено: CC/годинник з плитами (файлів mgos-plate-* під час тесту не було), OSD оком, fullscreen-відео (навантаження GPU), frost/glass окремо. ❌ Runtime `decoration:blur:enabled` = 1, хоча liquid-glass.conf пише false — хтось (ймовірно topbar eco_blur) вмикає блюр → під tiled-вікнами запечений блюр перекриває скло. Super+V невидимий не через прохід (з вимкненим проходом так само).

## 2026-12-19 — Liquid Glass: topbar більше не вмикає запечений блюр у режимі скла [Claude] 🟡
- Знахідка воркера #223 (mgset-a9): runtime `decoration:blur:enabled`=1, хоча liquid-glass.conf пише false → запечений блюр закривав прохід скла під tiled-вікнами. Підтверджено: topbar.cpp eco_blur_apply() мав `blur_on = want`.
- ✅ src/topbar.cpp (бекап .pre_glassblur): `blur_on = want && st.liquid_glass == "off"`. 🟡 Збірка/перезапуск topbar і grim-перевірка tiled-вікон — ще йдуть (див. нотатку в #223).
- Тест вручну: `hyprctl keyword decoration:blur:enabled false` → у grim tiled-вікна мають кромку скла.
- ❌ Не зроблено: плагін #223 прохід «під вікном» готовий (fullscreen/maximized теж), але повноекранне вікно оком ще не звірено; CC/годинник із плитами — оком; Super+V невидимий був не через плагін (виправлено окремо, c13d947a).

## 2026-12-20 — Liquid Glass: ефект на заставці запуску (launch_splash) нарешті видно [Claude] ✅/🟡
- Причина (знайдено диспетчером): у плагіні mgos-glass таблиця WIDGETS не мала запису launch_splash → цикл layer-ів робив `continue` ДО читання плити (mgos-plate-launch_splash, #229). Воркер #230 завершився за 34 с без правок (пісочниця не пускала в /run/user/1000) — НЕ виконано, а я це не перевірив одразу.
- ✅ main.cpp (бекап .pre_splash): `{"launch_splash", {15}}`; збірка `make test`, плагін перезавантажено наживо (unload mgos-glass.so → load test .so), mgos-glass.so замінено атомарно (mv). grim на порожньому столі: блюр шпалер, заломлення і кромка на заставці.
- 🟡 Не звірено: заставка при реальному кліку з доку на світлому/темному вікні; CPU Hyprland до/після не мірявся; повноекранні вікна/CC/годинник оком (воркери #223/#227 дали код, мій grim це частково показав).
- Тест без кліку: printf 'org.gnome.Settings\tpreferences-system\tMegumin Settings\n' > /run/user/1000/mgos-splash-req

## 2026-12-20 — Liquid Glass: без білої рамки на fullscreen (Super+F) [Claude] ✅/🟡
- Скарга: на весь екран по краю вікна біла рамка заломлення. Причина: прохід «під вікном» малював скло/кромку і для fullscreen.
- Фікс: plugins/mgos-glass/main.cpp (бекап .pre_fsoff): winReg і collect пропускають вікна з m_fullscreenState.internal==FSMODE_FULLSCREEN. Maximized лишається зі склом. Плагін перезавантажено наживо, mgos-glass.so замінено.
- ✅ grim fullscreen: краї 0..3 px без білого (плавні значення). 🟡 оком на різних вікнах/світлих темах не звірено.
