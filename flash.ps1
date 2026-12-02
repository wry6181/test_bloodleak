param(
    [string]$Elf = (Join-Path $PSScriptRoot 'build\test_device_blood_leak.elf')
)

$candidates = Get-ChildItem (Join-Path $env:USERPROFILE '.pico-sdk\picotool\*\picotool\picotool.exe') -ErrorAction SilentlyContinue |
    Sort-Object FullName -Descending
$picotool = $candidates |
    Where-Object { $_.Directory.Parent.Name -match '^\d+(\.\d+)*$' } |
    Select-Object -First 1 -ExpandProperty FullName
if (-not $picotool) {
    $picotool = $candidates | Select-Object -First 1 -ExpandProperty FullName
}

if (-not $picotool) {
    Write-Error "Windows picotool.exe not found under $env:USERPROFILE\.pico-sdk\picotool"
    exit 1
}

Write-Host "Using $picotool"

# Windows picotool does not support 'load -f' for RP2040, so reboot into
# BOOTSEL mode first and then load without forcing.
& $picotool reboot -f -u
Start-Sleep -Seconds 2
& $picotool load $Elf -x

exit $LASTEXITCODE
