NookUI for Linux

Install:   ./install.sh      (no sudo; adds NookUI to your app menu and starts it with your session)
Run without installing:   ./NookUI
Uninstall: ~/.local/share/NookUI/uninstall.sh
Updates:   NookUI tells you when a new version is out; one click installs it.

Requirements: glibc 2.35 or newer (Ubuntu 22.04, Linux Mint 21, Debian 12, Fedora 36, Arch... or later),
Vulkan drivers, and a desktop with compositing.

X11 and Wayland sessions both work (on Wayland, NookUI runs through XWayland).
On Wayland, apps cannot read other windows: Liquid glass and blur show your wallpaper, not the windows behind.
On Sway / Hyprland, dragging files to and from the shelf is limited by the compositor.

Settings: ~/.config/NookUI/reglages.ini
