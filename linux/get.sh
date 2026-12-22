#!/usr/bin/env bash
# Installe NookUI sur Linux en une commande :
#   curl -fsSL https://raw.githubusercontent.com/vicaud/NookUI/main/linux/get.sh | bash
set -euo pipefail
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
echo "Downloading NookUI..."
curl -fsSL "https://github.com/vicaud/NookUI/releases/latest/download/NookUI-linux-x86_64.tar.gz" | tar xz -C "$TMP"
bash "$TMP/NookUI-linux/install.sh"
