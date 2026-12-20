#!/usr/bin/env python3
"""
Construit le paquet de release au format OpenKNX, lisible par l'OpenKNX Toolbox :

  KinconyNx-KNX-Release-<version>.zip
  ├── Readme-Release.txt
  ├── data/
  │   ├── content.xml                      liste l'application ETS et les produits/firmwares
  │   ├── KinconyNx-KNX.xml                application ETS (à convertir en .knxprod)
  │   └── Upload-Firmware-Generic-ESP32.ps1
  ├── ETS-Applikation/Build-knxprod.ps1
  ├── Firmware/Kincony-Nx/
  │   ├── firmware-KinconyNx.factory.bin   image complète (flash USB en 0x0)
  │   ├── firmware-KinconyNx.bin           image application (OTA)
  │   ├── USB-Upload-Firmware.ps1
  │   └── OTA-Upload-Firmware.ps1
  └── HomeAssistant/n10…n60_modbus.yaml

Usage : python3 scripts/package_release.py   (après « pio run -e nx »)
"""
from pathlib import Path
import shutil
import sys
import zipfile

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / ".pio" / "build" / "nx"
APP = "KinconyNx-KNX"
DEVICE = "Kincony-Nx"
FW = "firmware-KinconyNx"
MODELS = ["N10", "N20", "N30", "N60"]


def main():
    version = (ROOT / "VERSION").read_text().strip()
    for f in ("firmware.factory.bin", "firmware.bin"):
        if not (BUILD / f).exists():
            sys.exit(f"{BUILD / f} absent : lancer d'abord « pio run -e nx »")

    out = ROOT / "release"
    if out.exists():
        shutil.rmtree(out)
    data = out / "data"
    fwdir = out / "Firmware" / DEVICE
    ets = out / "ETS-Applikation"
    ha = out / "HomeAssistant"
    for d in (data, fwdir, ets, ha):
        d.mkdir(parents=True)

    rel = ROOT / "scripts" / "release"
    shutil.copy(ROOT / "knx" / f"{APP}.xml", data / f"{APP}.xml")
    shutil.copy(rel / "Upload-Firmware-Generic-ESP32.ps1", data)
    shutil.copy(rel / "OTA-Upload-Firmware-Generic.ps1", data)
    shutil.copy(rel / "Build-knxprod.ps1", ets)
    shutil.copy(rel / "Readme-Release.txt", out)
    shutil.copy(BUILD / "firmware.factory.bin", fwdir / f"{FW}.factory.bin")
    shutil.copy(BUILD / "firmware.bin", fwdir / f"{FW}.bin")
    (fwdir / "USB-Upload-Firmware.ps1").write_text(
        f"../../data/Upload-Firmware-Generic-ESP32.ps1 {FW}.factory.bin\n", encoding="utf-8")
    (fwdir / "OTA-Upload-Firmware.ps1").write_text(
        f"../../data/OTA-Upload-Firmware-Generic.ps1 {FW}.bin\n", encoding="utf-8")
    for y in sorted((ROOT / "homeassistant").glob("*.yaml")):
        shutil.copy(y, ha)

    lines = ['<?xml version="1.0" encoding="UTF-8"?>', "<Content>",
             f'    <ETSapp Name="{APP}" XmlFile="{APP}.xml" />', "    <Products>"]
    for m in MODELS:
        # Convention OpenKNX Toolbox : on désigne l'image applicative (.bin), envoyée telle quelle en OTA ;
        # pour le flash USB, la Toolbox prend d'elle-même le .factory.bin placé à côté.
        lines.append(f'         <Product Name="Kincony-{m}" Firmware="../Firmware/{DEVICE}/{FW}.bin" '
                     f'Processor="ESP32" />')
    lines += ["    </Products>", "</Content>"]
    (data / "content.xml").write_text("\n".join(lines) + "\n", encoding="utf-8")

    (out / "VERSION").write_text(version + "\n", encoding="utf-8")

    zpath = ROOT / f"{APP}-Release-{version}.zip"
    with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
        for f in sorted(out.rglob("*")):
            if f.is_file():
                z.write(f, f.relative_to(out).as_posix())
    print(f"Paquet créé : {zpath.name}")


if __name__ == "__main__":
    main()
