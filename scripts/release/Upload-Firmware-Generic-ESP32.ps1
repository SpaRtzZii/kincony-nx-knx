# Flash USB du firmware complet (factory.bin en 0x0) sur un Kincony N10/N20/N30/N60.
# Prérequis : esptool dans ~/bin (fourni avec les outils OpenKNX) ou « pip install esptool ».
# Sauvegardez d'abord le firmware d'origine :
#   esptool --chip esp32s3 read_flash 0 0x1000000 sauvegarde_kcs.bin
$firmware = Join-Path (Get-Item .).FullName $args[0]
$esptool = Join-Path $HOME "bin/esptool.exe"
if (-not (Test-Path -PathType Leaf $esptool)) { $esptool = "esptool" }

# ESP32-S3 en USB natif (VID 303A)
$port = $null
Get-PnpDevice -Class Ports -ErrorAction SilentlyContinue | Where-Object { $_.Present -and $_.InstanceId -like "USB\VID_303A*" } |
    ForEach-Object { if ($_.Name -match "COM\d{1,3}") { $port = $Matches[0] } }

Write-Host "Flash de $firmware" -ForegroundColor Green
if ($port) { & $esptool --chip esp32s3 --port $port --baud 921600 write_flash 0x0 $firmware }
else       { & $esptool --chip esp32s3 --baud 921600 write_flash 0x0 $firmware }
timeout /T -1
