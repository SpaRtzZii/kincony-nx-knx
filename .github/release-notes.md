**Version de test** : Modbus TCP validé sur un Kincony N60 ; la partie KNX n'est pas encore testée sur matériel.

Paquet au format OpenKNX (compatible OpenKNX Toolbox) : firmware unique pour Kincony N10 / N20 / N30 / N60, application ETS (XML à convertir en .knxprod), configurations Home Assistant.

- Premier flash par USB : `Firmware/Kincony-Nx/firmware-KinconyNx.factory.bin` à l'adresse 0x0.
- Mises à jour suivantes : `firmware-KinconyNx.bin` depuis la page web `/update`.

Voir [CHANGELOG.md](https://github.com/SpaRtzZii/kincony-nx-knx/blob/main/CHANGELOG.md) et le Readme-Release.txt du paquet.
