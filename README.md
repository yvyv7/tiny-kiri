# 1. Core dependencies (required for compilation and runtime, 11 total)
sudo pacman -S --needed base-devel wlroots wayland wayland-protocols \
  pixman libxkbcommon libdrm cairo gdk-pixbuf2 gtk4 librsvg \
  dbus xorg-xwayland

# 2. Optional feature dependencies (install as needed for the full experience)
# Volume/media/network/Bluetooth panels
sudo pacman -S --needed pipewire wireplumber playerctl networkmanager bluez bluez-utils
# Dynamic wallpaper / lockscreen music visualizer / browser file popup
sudo pacman -S --needed ffmpeg cava xdg-desktop-portal xdg-desktop-portal-gtk
# Terminal, input method, and fonts
sudo pacman -S --needed kitty fcitx5 ttf-jetbrains-mono-nerd noto-fonts-cjk noto-fonts-emoji

# 2. Build
make -j$(nproc)

# 3. Recommended to launch from a pure TTY
./tiny-niri

# 4. Load environment variables
...
