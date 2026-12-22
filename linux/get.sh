#!/usr/bin/env bash
# Installe NookUI sur Linux en une commande :
#   curl -fsSL https://raw.githubusercontent.com/vicaud/NookUI/main/linux/get.sh | bash
set -euo pipefail
case "$(uname -m)" in
  x86_64) ARCH=x86_64 ;;
  aarch64|arm64) ARCH=aarch64 ;;
  *) echo "NookUI has no build for $(uname -m)." >&2; exit 1 ;;
esac
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
echo "Downloading NookUI..."
URL="https://github.com/vicaud/NookUI/releases/latest/download/NookUI-linux-$ARCH.tar.gz"
if command -v curl >/dev/null; then curl -fsSL "$URL" -o "$TMP/n.tgz"; else wget -qO "$TMP/n.tgz" "$URL"; fi
tar xzf "$TMP/n.tgz" -C "$TMP"
bash "$TMP/NookUI-linux/install.sh"
