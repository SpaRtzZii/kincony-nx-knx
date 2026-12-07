# Construit le fichier .knxprod à partir de l'application ETS fournie dans ../data
# Inspiré de Build-knxprod.ps1 d'OpenKNX OGM-Common (GPL-3.0).
# Prérequis : ETS 5 ou 6 installé et OpenKNXproducer dans ~/bin
#             (https://github.com/OpenKNX/OpenKNXproducer/releases)
$producer = Join-Path $HOME "bin/OpenKNXproducer.exe"
if (-not (Test-Path -PathType Leaf $producer)) {
    Write-Host "OpenKNXproducer introuvable dans ~/bin." -ForegroundColor Red
    Write-Host "Téléchargez-le : https://github.com/OpenKNX/OpenKNXproducer/releases puis suivez son Readme."
    timeout /T -1
    exit 1
}
$xml = Get-ChildItem ../data/*.xml -Exclude content.xml | Select-Object -First 1
$name = [System.IO.Path]::GetFileNameWithoutExtension($xml)
& $producer knxprod --NoXsd --Output="./$name.knxprod" "../data/$name.xml"
if ($?) { Write-Host "Créé : $name.knxprod – à importer dans le catalogue ETS" -ForegroundColor Green }
timeout /T 20
