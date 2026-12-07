# Pré-build PlatformIO : régénère knxprod.h, version.h, le XML ETS et les YAML Home Assistant
# pour que le firmware et l'application ETS restent toujours alignés.
Import("env")

import subprocess
import sys

root = env.subst("$PROJECT_DIR")
if subprocess.call([env.subst("$PYTHONEXE"), f"{root}/tools/gen_knx.py"]) != 0:
    sys.exit("Échec de tools/gen_knx.py")
