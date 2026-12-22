#!/usr/bin/env bash
# Prépare l'AppImage et l'archive à partir d'un dossier de compilation.
#   package.sh <build> <sdk> <x86_64|aarch64> <sortie>
set -euo pipefail
BUILD=$(realpath "$1"); SDK=$(realpath "$2"); ARCH=$3; OUT=$(realpath -m "$4")
HERE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
export APPIMAGE_EXTRACT_AND_RUN=1 LD_LIBRARY_PATH="$SDK/lib" NO_STRIP=1 ARCH
mkdir -p "$OUT"; WORK=$(mktemp -d); APP="$WORK/AppDir"
mkdir -p "$APP/usr/bin"
cp "$BUILD/NookUI" "$APP/usr/bin/"; strip "$APP/usr/bin/NookUI"
cp -r "$HERE/../assets" "$APP/usr/bin/"
cat > "$WORK/nookui.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=NookUI
Comment=A Dynamic Island for your desktop
Exec=NookUI
Icon=nookui
Terminal=false
Categories=Utility;
DESKTOP
python3 - "$HERE/../assets/app.png" "$WORK/nookui.png" <<'PY' || convert "$HERE/../assets/app.png" -resize 256x256 "$WORK/nookui.png"
import sys
from PIL import Image
Image.open(sys.argv[1]).convert("RGBA").resize((256, 256)).save(sys.argv[2])
PY
curl -fsSL -o "$WORK/linuxdeploy" "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-$ARCH.AppImage"
chmod +x "$WORK/linuxdeploy"
# GLib, Wayland et Vulkan viennent toujours du système : ils doivent
# correspondre au bureau et à ses greffons.
EX=(); for l in 'libglib-2.0*' 'libgobject-2.0*' 'libgio-2.0*' 'libgmodule-2.0*' 'libwayland-client*' 'libffi*' 'libpcre*' 'libmount*' 'libblkid*' 'libselinux*' 'libsystemd*' 'libdbus-1*' 'libvulkan*'; do EX+=(--exclude-library "$l"); done
"$WORK/linuxdeploy" --appdir "$APP" -e "$APP/usr/bin/NookUI" -d "$WORK/nookui.desktop" -i "$WORK/nookui.png" "${EX[@]}"
(cd "$WORK" && LDAI_OUTPUT="NookUI-$ARCH.AppImage" OUTPUT="NookUI-$ARCH.AppImage" ./linuxdeploy --appdir "$APP" "${EX[@]}" --output appimage)
mv "$WORK/NookUI-$ARCH.AppImage" "$OUT/"
# Archive : même contenu, bibliothèques à côté de l'exécutable.
T="$WORK/NookUI-linux"; mkdir -p "$T"
cp -r "$APP/usr/bin/NookUI" "$APP/usr/bin/assets" "$T/"
cp -a "$APP"/usr/lib/lib* "$T/"
patchelf --set-rpath '$ORIGIN' "$T/NookUI"
for f in "$T"/lib*; do [ -L "$f" ] || patchelf --set-rpath '$ORIGIN' "$f"; done
cp "$HERE/install.sh" "$HERE/uninstall.sh" "$HERE/README.txt" "$T/"; chmod +x "$T"/*.sh
tar czf "$OUT/NookUI-linux-$ARCH.tar.gz" -C "$WORK" NookUI-linux
ls "$T"; ls -la "$OUT"
