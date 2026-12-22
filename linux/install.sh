#!/usr/bin/env bash
# Installe NookUI pour l'utilisateur courant (sans sudo) :
#   ~/.local/share/NookUI, raccourci dans le menu, démarrage automatique.
set -euo pipefail
HERE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
DEST="${XDG_DATA_HOME:-$HOME/.local/share}/NookUI"
APPS="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
AUTOSTART="${XDG_CONFIG_HOME:-$HOME/.config}/autostart"

# Le démarrage automatique n'est ajouté qu'à la première installation : une
# mise à jour respecte le choix fait dans les réglages.
FIRST=1; [ -x "$DEST/NookUI" ] && FIRST=0
pkill -x NookUI 2>/dev/null || true
for _ in $(seq 1 30); do pgrep -x NookUI >/dev/null 2>&1 || break; sleep 0.1; done
mkdir -p "$DEST" "$APPS" "$AUTOSTART"
cp -r --remove-destination "$HERE"/NookUI "$HERE"/lib* "$HERE"/assets "$DEST"/
cp "$HERE"/uninstall.sh "$DEST"/
chmod +x "$DEST/NookUI" "$DEST/uninstall.sh"

desktop_entry() {
cat <<DESKTOP
[Desktop Entry]
Type=Application
Name=NookUI
Comment=A Dynamic Island for your desktop
Exec="$DEST/NookUI"
Icon=$DEST/assets/app.png
Terminal=false
Categories=Utility;
X-GNOME-Autostart-enabled=true
DESKTOP
}
desktop_entry > "$APPS/nookui.desktop"
if [ "$FIRST" = 1 ]; then desktop_entry > "$AUTOSTART/nookui.desktop"; fi

echo "NookUI installed in $DEST"
echo "Starting it now (start with session: see Settings > Behaviour)."
setsid "$DEST/NookUI" >/dev/null 2>&1 < /dev/null &
