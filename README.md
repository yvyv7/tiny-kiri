# tiny-kiri

A lightweight, high-performance Wayland desktop environment and tiling compositor built on `wlroots` and GTK4. Designed for ultra-low memory footprint while delivering a complete, out-of-the-box desktop experience with integrated system panels, dynamic theming, and audio/network controls.

<img width="1920" height="1200" alt="screenshot_20261211_180432" src="https://github.com/user-attachments/assets/a2ee342c-996a-49a1-9081-ea9d04e1b6aa" />

## Quick Start

### 1. Install dependencies （Arch）
```
sudo pacman -S --needed base-devel wlroots wayland wayland-protocols \
  pixman libxkbcommon libdrm cairo gdk-pixbuf2 gtk4 librsvg \
  dbus xorg-xwayland pipewire wireplumber playerctl \
  networkmanager bluez bluez-utils ffmpeg cava \
  xdg-desktop-portal xdg-desktop-portal-gtk kitty fcitx5 \
  ttf-jetbrains-mono-nerd noto-fonts-cjk noto-fonts-emoji
```

### Debian / Ubuntu

> **Note:** `tiny-kiri` requires **wlroots 0.20** (`libwlroots-0.20-dev`), which is available in Debian Testing/Sid and newer Ubuntu releases. On Debian 13 (Trixie) or Ubuntu 24.04 LTS, build and install `wlroots 0.20` from source first.

  ```bash
  # 1. Core dependencies (required for compilation and runtime)
  sudo apt update
  sudo apt install -y build-essential pkg-config \
    libwlroots-0.20-dev libwayland-dev wayland-protocols \
    libpixman-1-dev libxkbcommon-dev libdrm-dev \
    libcairo2-dev libgdk-pixbuf-2.0-dev libgtk-4-dev librsvg2-dev \
    dbus xwayland
  
  # 2. Optional feature dependencies (audio, network, bluetooth, live wallpaper, lock wave, portal)
  sudo apt install -y pipewire wireplumber playerctl \
    network-manager bluez \
    ffmpeg cava xdg-desktop-portal xdg-desktop-portal-gtk \
    kitty fcitx5 fonts-jetbrains-mono fonts-noto-cjk fonts-noto-color-emoji
  ```

### 2. Build
make -j$(nproc)

### 3. Launch (recommended from a pure TTY)
./tiny-niri

### 4. Load environment variables
...


<img width="1920" height="1200" alt="screenshot_20261211_180522" src="https://github.com/user-attachments/assets/3e655b78-e935-4610-a1e7-a48ffef22a7b" />

<img width="1920" height="1200" alt="screenshot_20261212_011208" src="https://github.com/user-attachments/assets/7000d63d-1d12-4782-aea9-6bb22a414728" />

<img width="1920" height="1200" alt="screenshot_20261211_025901" src="https://github.com/user-attachments/assets/df794293-7824-4840-82ed-3586a99fc476" />
