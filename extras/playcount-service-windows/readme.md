# MPD Playcount Service (Windows)

A lightweight background daemon written in PowerShell that tracks song playback via MPD's `idle` protocol and increments the `play_count` sticker directly in MPD's sticker database.
Because it runs independently of **Grouping-Client**, plays are counted even when the client is closed (e.g., when controlling MPD via mobile apps).

## How It Works
- Connects directly to MPD via TCP (`idle player` — near-zero CPU usage when idle).
- Counts a track as played once it has been actively playing for **30% of its duration or 60 seconds** (whichever comes first, configurable via `$minPercent` and `$maxSeconds`).
- Stores the counter in MPD's native sticker database (`sticker set song <uri> play_count <count>`).

## Requirements
- MPD configured with `sticker_file` enabled in `mpd.conf`
- Windows PowerShell 5.1+
- [NSSM (Non-Sucking Service Manager)](https://nssm.cc) to run the script as a Windows service

## Installation (Windows Service via NSSM)

1. Copy `playcount.ps1` to your MPD directory (e.g., `C:\Program Files\MPD\playcount.ps1`) and adjust `$mpdHost`, `$mpdPort`, or `$mpdPassword` at the top of the script if needed.
2. Open PowerShell **as Administrator** and register the service:

```powershell
& "C:\Program Files\MPD\nssm.exe" install MPDPlaycount "C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe"
& "C:\Program Files\MPD\nssm.exe" set MPDPlaycount AppParameters "-NoProfile -ExecutionPolicy Bypass -File playcount.ps1"
& "C:\Program Files\MPD\nssm.exe" set MPDPlaycount AppDirectory "C:\Program Files\MPD"
& "C:\Program Files\MPD\nssm.exe" set MPDPlaycount DisplayName "MPD Playcount Service"
& "C:\Program Files\MPD\nssm.exe" set MPDPlaycount Description "Increments MPD song play_count stickers in the background"
& "C:\Program Files\MPD\nssm.exe" set MPDPlaycount Start SERVICE_AUTO_START
& "C:\Program Files\MPD\nssm.exe" start MPDPlaycount
```

*(Optional)* Enable automatic log rotation for troubleshooting:

```powershell
& "C:\Program Files\MPD\nssm.exe" set MPDPlaycount AppStdout "C:\Program Files\MPD\playcount.log"
& "C:\Program Files\MPD\nssm.exe" set MPDPlaycount AppStderr "C:\Program Files\MPD\playcount.log"
& "C:\Program Files\MPD\nssm.exe" set MPDPlaycount AppRotateFiles 1
& "C:\Program Files\MPD\nssm.exe" set MPDPlaycount AppRotateOnline 1
& "C:\Program Files\MPD\nssm.exe" set MPDPlaycount AppRotateBytes 1048576
```
