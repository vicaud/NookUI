#!/usr/bin/env bash
# Installe NookUI sur macOS en une commande :
#   curl -fsSL https://raw.githubusercontent.com/vicaud/NookUI/main/mac/install.sh | bash
# Télécharge la dernière version, la place dans Applications, la lance et
# l'ajoute aux éléments ouverts à la connexion.
set -euo pipefail
URL="https://github.com/vicaud/NookUI/releases/latest/download/NookUI-macos.zip"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

echo "Downloading NookUI..."
curl -fsSL "$URL" -o "$TMP/NookUI-macos.zip"
ditto -x -k "$TMP/NookUI-macos.zip" "$TMP"

DEST="/Applications"
[ -w "$DEST" ] || { DEST="$HOME/Applications"; mkdir -p "$DEST"; }
pkill -x NookUI 2>/dev/null || true
rm -rf "$DEST/NookUI.app"
mv "$TMP/NookUI.app" "$DEST/"
# Téléchargé par curl : pas de quarantaine, mais on nettoie au cas où.
xattr -cr "$DEST/NookUI.app" 2>/dev/null || true

# Démarrage à la connexion.
AGENT="$HOME/Library/LaunchAgents/io.github.vicaud.nookui.plist"
mkdir -p "$(dirname "$AGENT")"
cat > "$AGENT" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>Label</key><string>io.github.vicaud.nookui</string>
  <key>ProgramArguments</key><array><string>$DEST/NookUI.app/Contents/MacOS/NookUI</string></array>
  <key>RunAtLoad</key><true/>
</dict></plist>
PLIST

open "$DEST/NookUI.app"
echo "NookUI installed in $DEST and started. It will also start when you log in."
echo "To uninstall: rm -rf \"$DEST/NookUI.app\" \"$AGENT\""
