#!/usr/bin/env bash
# Flash an RP-series device from WSL.
#
# WSL2 has no USB passthrough, so the Linux picotool cannot see the Pico.
# Use the picotool.exe installed on the Windows side instead, converting
# the firmware path to a Windows path.
set -euo pipefail

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
ELF=${1:-"$SCRIPT_DIR/build/test_device_blood_leak.elf"}

# Native Linux: the local picotool can talk to USB directly.
if ! grep -qi microsoft /proc/version 2>/dev/null; then
    exec "${HOME}/.pico-sdk/picotool/2.1.0/picotool/picotool" load "$ELF" -fx
fi

WIN_HOME=$(powershell.exe -NoProfile -Command '$env:USERPROFILE' | tr -d '\r')
WIN_HOME_WSL=$(wslpath -u "$WIN_HOME")

# Prefer the newest stable version, fall back to any installed version.
PICOTOOL_EXE=""
while IFS= read -r exe; do
    version=$(basename "$(dirname "$(dirname "$exe")")")
    if [[ "$version" =~ ^[0-9]+(\.[0-9]+)*$ ]]; then
        PICOTOOL_EXE=$exe
        break
    fi
done < <(find "$WIN_HOME_WSL/.pico-sdk/picotool" -maxdepth 3 -name picotool.exe 2>/dev/null | sort -Vr)

if [[ -z "$PICOTOOL_EXE" ]]; then
    echo "error: Windows picotool.exe not found under $WIN_HOME\\.pico-sdk\\picotool" >&2
    exit 1
fi

WIN_ELF=$(wslpath -w "$(realpath "$ELF")")
echo "Using $PICOTOOL_EXE"

# Windows picotool does not support 'load -f' for RP2040, so reboot into
# BOOTSEL mode first and then load without forcing.
if ! "$PICOTOOL_EXE" reboot -f -u; then
    echo "warning: could not request BOOTSEL reboot; trying to flash anyway" >&2
fi
sleep 2

for attempt in 1 2 3; do
    if "$PICOTOOL_EXE" load "$WIN_ELF" -x; then
        exit 0
    fi
    if [[ $attempt -lt 3 ]]; then
        sleep 1
    fi
done

echo "error: flashing failed. Hold BOOTSEL while connecting the Pico and run again." >&2
exit 1
