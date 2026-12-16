#!/usr/bin/env bash
# Installe NookUI pour l'utilisateur courant (sans sudo) :
#   ~/.local/share/NookUI, raccourci dans le menu, démarrage automatique.
set -euo pipefail
HERE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
DEST="${XDG_DATA_HOME:-$HOME/.local/share}/NookUI"
APPS="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
AUTOSTART="${XDG_CONFIG_HOME:-$HOME/.config}/autostart"

pkill -x NookUI 2>/dev/null || true
mkdir -p "$DEST" "$APPS" "$AUTOSTART"
cp -r "$HERE"/NookUI "$HERE"/lib* "$HERE"/assets "$DEST"/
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
desktop_entry > "$AUTOSTART/nookui.desktop"

echo "NookUI installed in $DEST"
echo "It will start automatically with your session. Starting it now..."
nohup "$DEST/NookUI" >/dev/null 2>&1 &
