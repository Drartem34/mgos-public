#!/bin/bash
# install-storage-perms.sh (#171) — запускати ОДИН раз від root:
#   pkexec /home/doki/.local/share/mgos/recovery/install-storage-perms.sh
# Ставить root-owned helper + polkit action org.mgos.storage.run + rule (wheel / doki без пароля).
set -euo pipefail
[ "$(id -u)" = 0 ] || { echo "потрібен root: pkexec $0" >&2; exit 1; }
SRC=/home/doki/.local/bin/mgos-storage-root
DST=/usr/local/libexec/mgos-storage-root
[ -f "$SRC" ] || { echo "нема $SRC" >&2; exit 1; }
install -d -m 0755 -o root -g root /usr/local/libexec
install -m 0755 -o root -g root "$SRC" "$DST"      # копія в root-owned місце: користувач не підмінить
cat > /usr/share/polkit-1/actions/org.mgos.storage.policy <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE policyconfig PUBLIC "-//freedesktop//DTD PolicyKit Policy Configuration 1.0//EN"
 "http://www.freedesktop.org/standards/PolicyKit/1/policyconfig.dtd">
<policyconfig>
  <action id="org.mgos.storage.run">
    <description>mgOS: очищення сховища (кеш pacman, сироти, журнали, coredump)</description>
    <message>Потрібні права для очищення сховища mgOS</message>
    <defaults>
      <allow_any>no</allow_any>
      <allow_inactive>no</allow_inactive>
      <allow_active>auth_admin_keep</allow_active>
    </defaults>
    <annotate key="org.freedesktop.policykit.exec.path">/usr/local/libexec/mgos-storage-root</annotate>
  </action>
</policyconfig>
EOF
cat > /etc/polkit-1/rules.d/49-mgos-storage.rules <<'EOF'
polkit.addRule(function(action, subject) {
    if (action.id == "org.mgos.storage.run" && subject.active && subject.local &&
        (subject.user == "doki" || subject.isInGroup("wheel"))) {
        return polkit.Result.YES;
    }
});
EOF
chmod 0644 /usr/share/polkit-1/actions/org.mgos.storage.policy /etc/polkit-1/rules.d/49-mgos-storage.rules
echo "OK: права для org.mgos.storage.run видано"
