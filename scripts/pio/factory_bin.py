# Post-build PlatformIO : produit firmware.factory.bin (image complète à flasher en 0x0),
# format attendu par l'OpenKNX Toolbox et les scripts USB-Upload d'OpenKNX.
Import("env")

import os
import subprocess
import sys

ESPTOOL_DIR = env.PioPlatform().get_package_dir("tool-esptoolpy")


def make_factory(source, target, env):
    build = env.subst("$BUILD_DIR")
    out = f"{build}/firmware.factory.bin"
    chip = env.get("BOARD_MCU")
    cfg = env.BoardConfig()
    cmd = [
        env.subst("$PYTHONEXE"), os.path.join(ESPTOOL_DIR, "esptool.py"), "--chip", chip, "merge_bin", "-o", out,
        "--flash_mode", "dio",
        "--flash_freq", cfg.get("build.f_flash", "80000000L").replace("000000L", "m"),
        "--flash_size", cfg.get("upload.flash_size", "16MB"),
    ]
    for offset, image in env.get("FLASH_EXTRA_IMAGES", []):
        cmd += [offset, env.subst(image)]
    cmd += [env.subst("$ESP32_APP_OFFSET") or "0x10000", f"{build}/firmware.bin"]
    print("factory.bin :", " ".join(cmd))
    envp = dict(os.environ, PYTHONPATH=ESPTOOL_DIR)
    if subprocess.call(cmd, env=envp) != 0:
        sys.exit("Échec de la création de firmware.factory.bin")


env.AddPostAction("$BUILD_DIR/firmware.bin", make_factory)
