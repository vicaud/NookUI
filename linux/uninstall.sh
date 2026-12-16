#!/usr/bin/env bash
# Désinstalle NookUI (les réglages de ~/.config/NookUI sont conservés).
set -euo pipefail
pkill -x NookUI 2>/dev/null || true
rm -f "${XDG_DATA_HOME:-$HOME/.local/share}/applications/nookui.desktop" \
      "${XDG_CONFIG_HOME:-$HOME/.config}/autostart/nookui.desktop"
rm -rf "${XDG_DATA_HOME:-$HOME/.local/share}/NookUI"
echo "NookUI removed. Settings kept in ~/.config/NookUI (delete it to reset)."
