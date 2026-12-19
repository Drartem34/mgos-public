#!/usr/bin/env bash
# ============================================================================
#  install_rime.sh — встановлення/видалення SDDM-сесії «Rime» (mgOS Rime)
#  Запускати з sudo (власник або Claude-диспетчер):
#    sudo ./install_rime.sh            # встановити
#    sudo ./install_rime.sh --uninstall # видалити
# ============================================================================
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SESSION_SRC="$SCRIPT_DIR/session/rime-session"
DESKTOP_SRC="$SCRIPT_DIR/rime.desktop"

SESSION_DST="/usr/local/bin/rime-session"
SESSIONS_DIR="/usr/local/share/mgos-sessions"
DESKTOP_DST="$SESSIONS_DIR/rime.desktop"
SDDM_CONF="/etc/sddm.conf.d/20-mgos-sessions.conf"

if [ "${EUID:-$(id -u)}" -ne 0 ]; then
    echo "Помилка: запустіть скрипт через sudo." >&2
    exit 1
fi

case "${1:-install}" in
    --uninstall|uninstall)
        rm -f "$SESSION_DST" "$DESKTOP_DST"
        echo "Видалено: $SESSION_DST і $DESKTOP_DST"
        exit 0
        ;;
    install|--install)
        if [ ! -f "$SESSION_SRC" ] || [ ! -f "$DESKTOP_SRC" ]; then
            echo "Помилка: не знайдено $SESSION_SRC або $DESKTOP_SRC" >&2
            exit 1
        fi
        if [ ! -f "$SDDM_CONF" ]; then
            echo "Попередження: $SDDM_CONF не знайдено; переконайтесь, що SDDM читає $SESSIONS_DIR" >&2
        fi
        install -d -m 755 "$SESSIONS_DIR"
        install -m 755 "$SESSION_SRC" "$SESSION_DST"
        install -m 644 "$DESKTOP_SRC" "$DESKTOP_DST"
        echo "Встановлено:"
        echo "  $SESSION_DST"
        echo "  $DESKTOP_DST"
        echo "Перевірте в SDDM після виходу з сесії."
        ;;
    *)
        echo "Використання: sudo $0 [install|--uninstall]" >&2
        exit 1
        ;;
esac
