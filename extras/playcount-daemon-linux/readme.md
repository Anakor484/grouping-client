# MPD Playcount Daemon (Linux)

Lightweight Python daemon for Linux that tracks song playback via MPD's `idle` protocol and stores the play count
in MPD's sticker database (`play_count`). The play counts are displayed directly in **Grouping-Client** under
**Song Info**.

## Requirements

* Python 3.10+ (standard library only, no external `pip` packages required)
* MPD with `sticker_file` enabled in `mpd.conf` (e.g., `sticker_file "~/.config/mpd/sticker.sql"`)
* `systemd` (for running as a background service)

## Installation (User Service – Recommended)

1. **Install the daemon script:**
   ```bash
   mkdir -p ~/.local/bin
   cp mpd-playcount-daemon.py ~/.local/bin/
   chmod +x ~/.local/bin/mpd-playcount-daemon.py
   ```

2. **Copy and adjust the configuration file:**
   ```bash
   mkdir -p ~/.config/mpd-playcount
   cp config ~/.config/mpd-playcount/config
   ```
   Edit `~/.config/mpd-playcount/config` if your MPD server runs on a remote host, custom port, or requires a password.

3. **Install and enable the `systemd` user service:**
   ```bash
   mkdir -p ~/.config/systemd/user
   cp mpd-playcount.service ~/.config/systemd/user/
   systemctl --user daemon-reload
   systemctl --user enable --now mpd-playcount.service
   ```

   *(Optional – WSL / headless setups: Run `sudo loginctl enable-linger $USER` so the user service starts automatically at boot without an active login session.)*

## Checking Status & Logs

```bash
systemctl --user status mpd-playcount.service
journalctl --user -u mpd-playcount.service -f
```