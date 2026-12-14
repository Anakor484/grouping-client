<#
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
#>

# This is a Windows sub-service, which counts MPD-Plays (use nssm for installing and registering)
# The playcounts then will be shown in Grouping-Client under Song Info.

# Address, port of your MPD host, can be IP or name.
$mpdHost = "YourHost.YourDomain.net"
$mpdPort = 6600
$mpdPassword = ""

# Counts a Track after 60 seconds playing or 30% of the song (for tracks shorter than ~3:20 minutes).
$minPercent = 0.3
$maxSeconds = 60

function Send-MpdCommand {
    param($writer, $reader, [string]$cmd)
    $writer.WriteLine($cmd)
    $lines = @()
    while (($line = $reader.ReadLine()) -ne $null) {
        if ($line -eq "OK") { break }
        if ($line.StartsWith("ACK")) { throw "MPD-Fehler bei '$cmd': $line" }
        $lines += $line
    }
    return $lines
}

function Quote-MpdArg([string]$arg) {
    return '"' + ($arg -replace '\\', '\\' -replace '"', '\"') + '"'
}

$currentSong = ""
$songDuration = 0
$accumulatedPlayTime = 0.0
$playStartTime = $null
$alreadyCounted = $false

Write-Host "MPD Playcount-Subservice gestartet (Ziel: $mpdHost`:$mpdPort)..." -ForegroundColor Cyan

while ($true) {
    try {
        $client = New-Object System.Net.Sockets.TcpClient($mpdHost, $mpdPort)
        $stream = $client.GetStream()
        $writer = New-Object System.IO.StreamWriter($stream)
        $reader = New-Object System.IO.StreamReader($stream)
        $writer.AutoFlush = $true

        $null = $reader.ReadLine()
        if ($mpdPassword -ne "") {
            $null = Send-MpdCommand $writer $reader "password $(Quote-MpdArg $mpdPassword)"
        }

        Write-Host "[$(Get-Date -Format 'HH:mm:ss')] Mit MPD verbunden." -ForegroundColor Green

        while ($client.Connected) {
            $statusLines = Send-MpdCommand $writer $reader "status"
            $songLines   = Send-MpdCommand $writer $reader "currentsong"

            $state    = ($statusLines | Where-Object { $_ -like "state: *" })    -replace "^state:\s*", ""
            $duration = ($statusLines | Where-Object { $_ -like "duration: *" }) -replace "^duration:\s*", ""
            $elapsed  = ($statusLines | Where-Object { $_ -like "elapsed: *" })  -replace "^elapsed:\s*", ""
            $file     = ($songLines   | Where-Object { $_ -like "file: *" })     -replace "^file:\s*", ""

            $elapsedSec = if ($elapsed -match "^\d+(\.\d+)?$") { [double]$elapsed } else { 0.0 }

            if ($playStartTime -ne $null) {
                $accumulatedPlayTime += ((Get-Date) - $playStartTime).TotalSeconds
                $playStartTime = $null
            }

            $restartedSameSong = ($file -eq $currentSong -and $alreadyCounted -and $elapsedSec -lt 5.0 -and $accumulatedPlayTime -gt 10.0)
            if ($file -ne $currentSong -or $state -eq "stop" -or $restartedSameSong) {
                $currentSong = if ($state -eq "stop") { "" } else { $file }
                $songDuration = if ($duration -match "^\d+(\.\d+)?$") { [double]$duration } else { 0 }
                $accumulatedPlayTime = 0.0
                $alreadyCounted = $false
            }

            $requiredSeconds = if ($songDuration -gt 0) {
                [Math]::Min($songDuration * $minPercent, $maxSeconds)
            } else {
                $maxSeconds
            }

            if ($currentSong -ne "" -and -not $alreadyCounted -and $accumulatedPlayTime -ge $requiredSeconds) {
                $quotedFile = Quote-MpdArg $currentSong
                $stickerLines = @()
                try {
                    $stickerLines = Send-MpdCommand $writer $reader "sticker get song $quotedFile play_count"
                } catch {
                    if ($_.Exception.Message -notlike "*no such sticker*") { throw }
                }

                $currentCount = 0
                if (($stickerLines -join "`n") -match "play_count=(\d+)") {
                    $currentCount = [int]$matches[1]
                }

                $newCount = $currentCount + 1
                $null = Send-MpdCommand $writer $reader "sticker set song $quotedFile play_count $newCount"

                $alreadyCounted = $true
                Write-Host "[$(Get-Date -Format 'HH:mm:ss')] +1 -> $currentSong (Neu: $newCount nach $([int]$accumulatedPlayTime)s)"
            }

            if ($state -eq "play" -and $currentSong -ne "") {
                $playStartTime = Get-Date
            }

            if ($state -eq "play" -and -not $alreadyCounted -and $currentSong -ne "") {
                $remainingMs = [Math]::Max(200, [int](($requiredSeconds - $accumulatedPlayTime) * 1000))
                $stream.ReadTimeout = $remainingMs
                try {
                    $null = Send-MpdCommand $writer $reader "idle player"
                } catch [System.IO.IOException] {
                    $writer.WriteLine("noidle")
                    while (($line = $reader.ReadLine()) -ne $null) {
                        if ($line -eq "OK" -or $line.StartsWith("ACK")) { break }
                    }
                } finally {
                    $stream.ReadTimeout = [System.Threading.Timeout]::Infinite
                }
            } else {
                $null = Send-MpdCommand $writer $reader "idle player"
            }
        }
    }
    catch {
        Write-Host "[$(Get-Date -Format 'HH:mm:ss')] Connection broken ($($_.Exception.Message)). Next try in 5s..." -ForegroundColor Yellow
        if ($client) { $client.Close() }
        $playStartTime = $null
        Start-Sleep -Seconds 5
    }
}