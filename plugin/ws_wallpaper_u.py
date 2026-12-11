#!/usr/bin/env python3
"""tiny-niri plugin example: automatically switch to a matching wallpaper per workspace (supports static images and mp4)"""
import glob, os, socket, sys

EXTS = (".png", ".jpg", ".jpeg", ".webp", ".mp4", ".webm", ".mkv", ".mov")

def find_sock():
    sock = os.environ.get("TINY_NIRI_SOCK")
    if sock and os.path.exists(sock):
        return sock
    rt = os.environ.get("XDG_RUNTIME_DIR", "/tmp")
    cands = sorted(glob.glob(os.path.join(rt, "tiny-niri-*.sock")))
    if not cands:
        sys.exit("tiny-niri IPC socket not found; please run inside a tiny-niri session")
    return cands[0]

def scan_wallpapers(folder):
    if not os.path.isdir(folder):
        sys.exit(f"Directory does not exist: {folder}")
    files = [
        os.path.join(folder, f)
        for f in sorted(os.listdir(folder))
        if not f.startswith(".") and f.lower().endswith(EXTS)
    ]
    if not files:
        sys.exit(f"No image or video wallpapers found in directory: {folder}")
    return files

def main():
    folder = os.path.expanduser(sys.argv[1] if len(sys.argv) > 1 else "~/Pictures")
    wps = scan_wallpapers(folder)
    sock_path = find_sock()

    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.connect(sock_path)
    print(f"[Connected] {sock_path} | Loaded {len(wps)} wallpapers, press Ctrl+C to exit")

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
                            print(f"Switched to workspace {ws} -> {os.path.basename(wp)}")
    except KeyboardInterrupt:
        print("\nPlugin exited (the desktop and status bar are completely unaffected)")
    finally:
        s.close()

if __name__ == "__main__":
    main()
