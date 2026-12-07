kincony-nx-knx – Kincony N10 / N20 / N30 / N60 : Modbus TCP + KNX/IP
=====================================================================

Ce paquet suit la structure des releases OpenKNX : il peut être ouvert par
l'OpenKNX Toolbox (et ses variantes) ou utilisé à la main.

1. Sauvegarder le firmware d'origine (une seule fois)
   esptool --chip esp32s3 read_flash 0 0x1000000 sauvegarde_kcs.bin
   Noter aussi les coefficients de correction de la page web KCS.

2. Flasher le firmware (identique pour les 4 modèles)
   Firmware/Kincony-Nx/USB-Upload-Firmware.ps1  (clic droit > Exécuter avec PowerShell)
   ou : esptool --chip esp32s3 write_flash 0x0 firmware-KinconyNx.factory.bin
   Mises à jour suivantes, sans câble : navigateur sur http://kincony-nx.local/update,
   fichier firmware-KinconyNx.bin (pas le .factory.bin) ; ou OTA-Upload-Firmware.ps1

3. Construire l'application ETS
   ETS-Applikation/Build-knxprod.ps1 (ETS + OpenKNXproducer requis), puis importer le .knxprod.
   Dans ETS : onglet Général > « Modèle Kincony » : N10, N20, N30, N60 ou détection automatique.

4. Home Assistant (Modbus TCP, port 502)
   HomeAssistant/nXX_modbus.yaml correspondant à votre modèle.

Important : le module est un appareil KNX IP en routage multicast (224.0.23.12).
Un routeur KNX IP (routage non sécurisé) est nécessaire pour atteindre le bus TP ;
une interface IP seule (tunneling) ne suffit pas.

Retour au firmware d'origine : esptool --chip esp32s3 write_flash 0 sauvegarde_kcs.bin
Documentation complète : README du dépôt GitHub.
