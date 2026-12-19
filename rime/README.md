# mgOS Rime — третя сесія SDDM (економність kiosk + функціонал mgOS)

Окремий режим роботи Hyprland поруч із **mgOS** та **kiosk**.
Ідея: функціонал і гарячі клавіші mgOS, але без blur, прозорості/скла та постійних фонових демонів; чорні панелі без «островків» (kosd-стиль).

## Ізоляція від mgOS і kiosk
- Живі файли Rime: `~/.config/rime/` (`hyprland/`, `SYSui/`, `bin/`, `state/`, `settings.json`).
- Дзеркало в репозиторії: `recovery/rime/`.
- Rime **ніколи** не читає і не змінює `~/.config/megumin-os/`, `~/.config/SYSui/`, `~/.config/hypr/`, `~/.config/hyprland/` або `kioskOS/`.
- `rime-session` ставить `RIME=1` і утримує `power-saver` через `powerprofilesctl launch` (після виходу/падіння PPD сам повертає попередній профіль; `gsettings`/GTK глобально не чіпаються).
- Усі скрипти/панелі Rime перед стартом перевіряють `RIME=1` та активний Hyprland із `rime.conf` (або `RIME_TEST=1` для ізольованого тесту).

## Структура
- `rime.desktop` — пункт «Rime» для `/usr/local/share/mgos-sessions/`
- `install_rime.sh` — встановлення/видалення `/usr/local/bin/rime-session` та `rime.desktop` (запускати з `sudo`)
- `session/rime-session` — запуск сесії (`powerprofilesctl launch --profile power-saver -- Hyprland -c ~/.config/rime/hyprland/rime.conf`)
- `files/hyprland/rime.conf` — конфіг Hyprland без blur/shadow/layerrule-прозорості
- `files/hyprland/touchpad.conf` — жести тачпада (3 пальці) і мінімальна анімація столів
- `files/bin/rime-wallpaper.sh` — прості статичні шпалери (`awww` або чорний `swaybg`, без відео/pixel_wallpaper)
- `files/settings.json` — налаштування Rime

## Встановлення (виконує власник або Claude з sudo)
```bash
sudo ./install_rime.sh
```
Видалення:
```bash
sudo ./install_rime.sh --uninstall
```

Відкат: вийти з сесії Rime → `sudo ./install_rime.sh --uninstall`; `~/.config/rime` можна просто видалити — mgOS/kiosk від нього не залежать.
Перед установкою (без sudo): `bash ~/.config/rime/SYSui/build.sh` (збирає `rime-osd`), `Hyprland --verify-config -c ~/.config/rime/hyprland/rime.conf`.

## Синхронізація в репо (робить Claude)
`bash ~/.config/rime/sync_rime.sh` — копіює конфіги/скрипти/исходники у `recovery/rime/` (без бінарників і `state/`).
`sync_from_system.sh` не змінено; Claude може додати в нього рядок `[ -x ~/.config/rime/sync_rime.sh ] && bash ~/.config/rime/sync_rime.sh`.

## OSD
`rime-osd` (layer `rime-osd`, OVERLAY, без input) — чорна плашка з вигинами, виїзд з-за верхнього краю.
Стартує on-demand з першого натискання гучності/яскравості; далі той самий бінарник працює як клієнт (`rime-osd vol|bri|notify текст|hide`) через `~/.config/rime/state/osd.sock`. У спокої ≈0.5 wakeup/с, 0 CPU.
Тест без сесії: `bash ~/.config/rime/SYSui/test_osd.sh` (RIME_TEST=1, скріни й заміри в `~/.config/rime/state/test/`).
Перевірка ізоляції: `bash ~/.config/rime/SYSui/md5_guard.sh файл` до/після.

## Чого в Rime НЕМАЄ (свідомо)
- topbar/dock mgOS: копії у `SYSui/src/{topbar,dock}.cpp` не збираються/не запускаються — polling 80 мс/2 с, 270–1300 wakeups/20 с, шляхи `~/.config/SYSui` (cards_osd, cc.sock).
- blur/прозорість, відео/pixel-шпалери, F4 toggle-mode (перемикав режими mgOS), clock-popover, dock-stash, cards, notify-центр (лишається dunst).

## Етапи розробки
1. **Етап 1 (готово)**: каркас.
2. **Етап 2 (agy)**: копії SYSui + `rime-osd`.
3. **Етап 3 (рев'ю Claude)**: ізоляція (F4, pkill awww, 30-с таймер), OSD підключено до клавіш, GtkFixed замість від'ємних margin, sync_rime.sh.
