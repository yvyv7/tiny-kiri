<img width="1920" height="1200" alt="screenshot_20261211_180432" src="https://github.com/user-attachments/assets/a2ee342c-996a-49a1-9081-ea9d04e1b6aa" />
<img width="1920" height="1200" alt="screenshot_20261211_180522" src="https://github.com/user-attachments/assets/3e655b78-e935-4610-a1e7-a48ffef22a7b" />
<img width="1920" height="1200" alt="screenshot_20261211_025901" src="https://github.com/user-attachments/assets/df794293-7824-4840-82ed-3586a99fc476" />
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
