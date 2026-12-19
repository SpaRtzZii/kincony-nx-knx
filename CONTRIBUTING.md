# Contribuer

Les contributions sont les bienvenues, par **pull request** depuis votre fork.
Seul le mainteneur peut écrire directement dans ce dépôt ; chaque PR est relue avant fusion.

1. Forkez le dépôt et créez une branche.
2. Compilez avec PlatformIO : `pio run -e nx`.
3. L'application ETS, `src/knxprod.h` et les YAML Home Assistant sont **générés** par
   `tools/gen_knx.py` : modifiez ce script, pas les fichiers générés, puis recommitez-les.
4. Indiquez dans la PR le modèle (N10/N20/N30/N60) sur lequel vous avez testé.

Les rapports de bug et retours de tests sur les modèles N10, N20 et N30 sont particulièrement utiles.
Pour une faille de sécurité, voir [SECURITY.md](SECURITY.md).
