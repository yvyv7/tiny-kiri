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



# 1. 核心依赖（编译与运行必需，共 11 个）
sudo pacman -S --needed base-devel wlroots wayland wayland-protocols \
  pixman libxkbcommon libdrm cairo gdk-pixbuf2 gtk4 librsvg \
  dbus xorg-xwayland

# 2. 可选功能依赖（按需安装，实现完整体验）
# 音量/媒体/网络/蓝牙面板
sudo pacman -S --needed pipewire wireplumber playerctl networkmanager bluez bluez-utils
# 动态壁纸 / 锁屏音乐波浪 / 浏览器文件弹窗
sudo pacman -S --needed ffmpeg cava xdg-desktop-portal xdg-desktop-portal-gtk
# 终端、输入法与字体
sudo pacman -S --needed kitty fcitx5 ttf-jetbrains-mono-nerd noto-fonts-cjk noto-fonts-emoji

# 2. 编译
make -j$(nproc)

# 3. 建议在纯 TTY 下启动
./tiny-niri

# 4. 载入环境变量
...
