#!/bin/bash
S=/home/doki/.local/share/mgos/recovery/scratch
if [ "$(hyprctl layers -j | grep -c mgos_apcatch)" = 1 ]; then
  hyprctl dispatch movecursor 882 1040 >/dev/null; python3 $S/uclick3.py right; sleep 0.6
fi
echo "catch now:$(hyprctl layers -j | grep -c mgos_apcatch)"
cat >> /home/doki/.local/share/mgos/recovery/docs/MGOS_LOG.md <<'EOF'

## 2026-12-15 · #199 перевірка наживо (uinput + grim) [Claude-воркер] 🟡
- Код не змінювався. ✅ Справжній ПКМ по іконці (kitty/Spotify) відкриває плашку над доком (kitty: Згорн./Екран/Float/Стіл/Нове, Закрити/Перезап./Примус, PID/RAM/CPU; іконки на місці); повторний ПКМ закриває (APDBG у /tmp/apdbg.log, також кліки власника).
- ❌ БАГ: пастка mgos_apcatch (TOP, весь екран, keyboard EXCLUSIVE) НЕ отримує вводу: Esc (uinput) і лівий клік повз (з рухом курсора) не закривають панель, «APDBG catch» у логу 0 разів, хоча шар змаплений 1920x1080. Гіпотези: GTK/gtk4-layer-shell перезаписує input region, або Hyprland не віддає фокус прозорому шару. Наступний крок: тимчасово без gdk_surface_set_input_region / фон rgba(0,0,0,0.01), перевірити фокус клавіатури.
- Примітка: uinput-пристрою треба ~1.5 с до першої події (scratch/uclick3.py, ukey2.py), інакше події губляться. Власник паралельно працював у сесії — тести обмежені.
EOF
/home/doki/.local/bin/ceo task note 199 "Перевірка наживо: ПКМ відкриває панель над доком, повторний ПКМ закриває - OK. БАГ: Esc і клік повз НЕ закривають - пастка mgos_apcatch не отримує вводу (APDBG catch=0). Код не змінював. Не перевірено: Discord-панель, утримання 0.4с, повзунок. Деталі в MGOS_LOG.md"
/home/doki/.local/bin/ceo task progress 199 85 "ПКМ відкр/закр OK; Esc/клік повз НЕ працюють (пастка без вводу) - потрібен фікс"
