#!/usr/bin/env python3
"""
***************************************************************************
*   Copyright (C) 2026 by Frank Ambacher                                  *
*   anakor@gmx.net                                                        *
*                                                                         *
*   This program is free software; you can redistribute it and/or modify  *
*   it under the terms of the GNU General Public License as published by  *
*   the Free Software Foundation; either version 2 of the License, or     *
*   (at your option) any later version.                                   *
*                                                                         *
*   This program is distributed in the hope that it will be useful,       *
*   but WITHOUT ANY WARRANTY; without even the implied warranty of        *
*   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
*   GNU General Public License for more details.                          *
*                                                                         *
*   You should have received a copy of the GNU General Public License     *
*   along with this program; if not, write to the                         *
*   Free Software Foundation, Inc.,                                       *
*   51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA.              *
***************************************************************************

Linux daemon which counts MPD plays via MPD stickers.
The playcounts will be shown in Grouping-Client under Song Info.
"""

import configparser
import os
import re
import signal
import socket
import sys
import time
from datetime import datetime

DEFAULT_CONFIG_PATH = "/etc/mpd-playcount.conf"

running = True

def log(msg: str):
    timestamp = datetime.now().strftime("%H:%M:%S")
    print(f"[{timestamp}] {msg}", flush=True)

def handle_signal(signum, frame):
    global running
    log(f"Signal {signum} empfangen, beende Daemon...")
    running = False
    sys.exit(0)

def load_config():
    cfg = {
        "host": os.getenv("MPD_HOST", "localhost"),
        "port": int(os.getenv("MPD_PORT", "6600")),
        "password": os.getenv("MPD_PASSWORD", ""),
        "min_percent": float(os.getenv("MPD_MIN_PERCENT", "0.3")),
        "max_seconds": float(os.getenv("MPD_MAX_SECONDS", "60")),
    }

    config_path = os.getenv("MPD_PLAYCOUNT_CONF", DEFAULT_CONFIG_PATH)
    if not os.path.exists(config_path):
        user_conf = os.path.expanduser("~/.config/mpd-playcount/config")
        if os.path.exists(user_conf):
            config_path = user_conf

    if os.path.exists(config_path):
        parser = configparser.ConfigParser()
        parser.read(config_path)
        if "mpd" in parser:
            cfg["host"] = parser["mpd"].get("host", cfg["host"])
            cfg["port"] = parser["mpd"].getint("port", cfg["port"])
            cfg["password"] = parser["mpd"].get("password", cfg["password"])
        if "rules" in parser:
            cfg["min_percent"] = parser["rules"].getfloat("min_percent", cfg["min_percent"])
            cfg["max_seconds"] = parser["rules"].getfloat("max_seconds", cfg["max_seconds"])

    return cfg

def quote_mpd_arg(arg: str) -> str:
    escaped = arg.replace("\\", "\\\\").replace('"', '\\"')
    return f'"{escaped}"'

class MpdClient:
    def __init__(self, host: str, port: int):
        self.sock = socket.create_connection((host, port), timeout=10.0)
        self.sock.settimeout(None)
        self._buf = bytearray()

        banner = self._readline()
        if not banner.startswith("OK MPD"):
            raise ConnectionError(f"Unerwarteter MPD-Banner: {banner}")

    def _readline(self) -> str:
        while True:
            nl = self._buf.find(b"\n")
            if nl != -1:
                line = bytes(self._buf[:nl]).decode("utf-8", errors="replace").rstrip("\r")
                del self._buf[:nl + 1]
                return line
            chunk = self.sock.recv(4096)
            if not chunk:
                raise ConnectionError("Verbindung vom MPD-Server geschlossen")
            self._buf.extend(chunk)

    def _writeline(self, line: str):
        self.sock.sendall((line + "\n").encode("utf-8"))

    def send_command(self, cmd: str) -> list[str]:
        self._writeline(cmd)
        lines = []
        while True:
            line = self._readline()
            if line == "OK":
                break
            if line.startswith("ACK"):
                raise RuntimeError(f"MPD-Fehler bei '{cmd}': {line}")
            lines.append(line)
        return lines

    def idle_with_timeout(self, timeout_sec: float | None):
        self._writeline("idle player")
        self.sock.settimeout(timeout_sec)
        try:
            while True:
                line = self._readline()
                if line == "OK":
                    break
                if line.startswith("ACK"):
                    raise RuntimeError(f"MPD-Fehler bei 'idle player': {line}")
        except socket.timeout:
            self.sock.settimeout(10.0)
            self._writeline("noidle")
            while True:
                line = self._readline()
                if line == "OK" or line.startswith("ACK"):
                    break
        finally:
            self.sock.settimeout(None)

    def close(self):
        try:
            self.sock.close()
        except Exception:
            pass

def parse_kv(lines: list[str]) -> dict[str, str]:
    data = {}
    for line in lines:
        if ": " in line:
            k, v = line.split(": ", 1)
            data[k] = v
    return data

def main():
    signal.signal(signal.SIGINT, handle_signal)
    signal.signal(signal.SIGTERM, handle_signal)

    cfg = load_config()
    host = cfg["host"]
    port = cfg["port"]
    password = cfg["password"]
    min_percent = cfg["min_percent"]
    max_seconds = cfg["max_seconds"]

    current_song = ""
    song_duration = 0.0
    accumulated_play_time = 0.0
    play_start_time: float | None = None
    already_counted = False

    log(f"MPD Playcount-Daemon gestartet (Ziel: {host}:{port})...")

    while running:
        client = None
        try:
            client = MpdClient(host, port)
            if password:
                client.send_command(f"password {quote_mpd_arg(password)}")

            log("Mit MPD verbunden.")

            while running:
                status = parse_kv(client.send_command("status"))
                song = parse_kv(client.send_command("currentsong"))

                state = status.get("state", "")
                file_path = song.get("file", "")

                try:
                    duration = float(status.get("duration", "0"))
                except ValueError:
                    duration = 0.0

                try:
                    elapsed_sec = float(status.get("elapsed", "0"))
                except ValueError:
                    elapsed_sec = 0.0

                if play_start_time is not None:
                    accumulated_play_time += time.monotonic() - play_start_time
                    play_start_time = None

                restarted_same_song = (
                    file_path == current_song
                    and already_counted
                    and elapsed_sec < 5.0
                    and accumulated_play_time > 10.0
                )

                if file_path != current_song or state == "stop" or restarted_same_song:
                    current_song = "" if state == "stop" else file_path
                    song_duration = duration if duration > 0 else 0.0
                    accumulated_play_time = 0.0
                    already_counted = False

                required_seconds = (
                    min(song_duration * min_percent, max_seconds)
                    if song_duration > 0
                    else max_seconds
                )

                if current_song and not already_counted and accumulated_play_time >= required_seconds:
                    quoted_file = quote_mpd_arg(current_song)
                    sticker_lines = []
                    try:
                        sticker_lines = client.send_command(f"sticker get song {quoted_file} play_count")
                    except RuntimeError as e:
                        if "no such sticker" not in str(e):
                            raise

                    current_count = 0
                    match = re.search(r"play_count=(\d+)", "\n".join(sticker_lines))
                    if match:
                        current_count = int(match.group(1))

                    new_count = current_count + 1
                    client.send_command(f"sticker set song {quoted_file} play_count {new_count}")

                    already_counted = True
                    log(f"+1 -> {current_song} (Neu: {new_count} nach {int(accumulated_play_time)}s)")

                if state == "play" and current_song:
                    play_start_time = time.monotonic()

                if state == "play" and not already_counted and current_song:
                    remaining_sec = max(0.2, required_seconds - accumulated_play_time)
                    client.idle_with_timeout(remaining_sec)
                else:
                    client.idle_with_timeout(None)

        except Exception as e:
            log(f"Verbindung unterbrochen ({e}). Nächster Versuch in 5s...")
            play_start_time = None
            if client:
                client.close()
            time.sleep(5)

if __name__ == "__main__":
    main()
