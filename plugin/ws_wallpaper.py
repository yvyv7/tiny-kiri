#!/usr/bin/env python3
"""tiny-niri 外挂插件示例：不同工作区自动切换对应壁纸（支持静态图与 mp4）"""
import glob, os, socket, sys

EXTS = (".png", ".jpg", ".jpeg", ".webp", ".mp4", ".webm", ".mkv", ".mov")

def find_sock():
    sock = os.environ.get("TINY_NIRI_SOCK")
    if sock and os.path.exists(sock):
        return sock
    rt = os.environ.get("XDG_RUNTIME_DIR", "/tmp")
    cands = sorted(glob.glob(os.path.join(rt, "tiny-niri-*.sock")))
    if not cands:
        sys.exit("未找到 tiny-niri IPC socket，请在 tiny-niri 会话内运行")
    return cands[0]

def scan_wallpapers(folder):
    if not os.path.isdir(folder):
        sys.exit(f"目录不存在: {folder}")
    files = [
        os.path.join(folder, f)
        for f in sorted(os.listdir(folder))
        if not f.startswith(".") and f.lower().endswith(EXTS)
    ]
    if not files:
        sys.exit(f"目录里没有找到图片或视频壁纸: {folder}")
    return files

def main():
    folder = os.path.expanduser(sys.argv[1] if len(sys.argv) > 1 else "~/Pictures")
    wps = scan_wallpapers(folder)
    sock_path = find_sock()

    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.connect(sock_path)
    print(f"[已连接] {sock_path} | 加载了 {len(wps)} 张壁纸，按 Ctrl+C 退出")

    last_ws = None
    buf = ""
    try:
        while True:
            chunk = s.recv(4096)
            if not chunk:
                break
            buf += chunk.decode("utf-8", errors="ignore")
            while "\n" in buf:
                line, buf = buf.split("\n", 1)
                if line.startswith("WS "):
                    parts = line.split()
                    if len(parts) >= 2 and parts[1].isdigit():
                        ws = int(parts[1])
                        if ws != last_ws:
                            last_ws = ws
                            wp = wps[(ws - 1) % len(wps)]
                            s.sendall(f"SET_WALLPAPER {wp}\n".encode("utf-8"))
                            print(f"切换到工作区 {ws} -> {os.path.basename(wp)}")
    except KeyboardInterrupt:
        print("\n插件已退出（桌面和状态栏不受任何影响）")
    finally:
        s.close()

if __name__ == "__main__":
    main()
