# Mise à jour réseau (ArduinoOTA) d'un Kincony Nx déjà équipé de ce firmware.
# Usage : OTA-Upload-Firmware-Generic.ps1 <firmware.bin> [adresse]   (défaut : kincony-nx.local)
# Prérequis : espota.py (fourni avec Arduino-ESP32 / PlatformIO) et Python.
$firmware = Join-Path (Get-Item .).FullName $args[0]
$target = if ($args[1]) { $args[1] } else { Read-Host "Adresse IP du module (Entrée = kincony-nx.local)" }
if (-not $target) { $target = "kincony-nx.local" }
$espota = Get-ChildItem -Recurse -Filter espota.py -Path (Join-Path $HOME ".platformio/packages") -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $espota) { Write-Host "espota.py introuvable (installer PlatformIO)." -ForegroundColor Red; timeout /T -1; exit 1 }
python $espota.FullName -i $target -p 3232 -f $firmware
timeout /T -1
