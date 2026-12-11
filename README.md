# tiny-kiri

A lightweight, high-performance Wayland desktop environment and tiling compositor built on `wlroots` and GTK4. Designed for ultra-low memory footprint while delivering a complete, out-of-the-box desktop experience with integrated system panels, dynamic theming, and audio/network controls.

## Quick Start

### 1. Install dependencies
sudo pacman -S --needed base-devel wlroots wayland wayland-protocols \
  pixman libxkbcommon libdrm cairo gdk-pixbuf2 gtk4 librsvg \
  dbus xorg-xwayland pipewire wireplumber playerctl \
  networkmanager bluez bluez-utils ffmpeg cava \
  xdg-desktop-portal xdg-desktop-portal-gtk kitty fcitx5 \
  ttf-jetbrains-mono-nerd noto-fonts-cjk noto-fonts-emoji

### 2. Build
make -j$(nproc)

### 3. Launch (recommended from a pure TTY)
./tiny-niri

### 4. Load environment variables
...

<img width="1920" height="1200" alt="screenshot_20261211_180432" src="https://github.com/user-attachments/assets/a2ee342c-996a-49a1-9081-ea9d04e1b6aa" />
<img width="1920" height="1200" alt="screenshot_20261211_180522" src="https://github.com/user-attachments/assets/3e655b78-e935-4610-a1e7-a48ffef22a7b" />
<img width="1920" height="1200" alt="screenshot_20261211_025901" src="https://github.com/user-attachments/assets/df794293-7824-4840-82ed-3586a99fc476" />
