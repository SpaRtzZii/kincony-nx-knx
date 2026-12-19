# Sécurité

## Signaler une vulnérabilité

Merci de **ne pas ouvrir de ticket public**. Utilisez le signalement privé de GitHub :
onglet **Security** → **Report a vulnerability**. Une réponse est donnée dès que possible.

## Versions suivies

Seule la dernière version publiée reçoit des correctifs.

## Bonnes pratiques d'installation

- Le firmware ne contacte aucun service cloud. Il n'a pas besoin d'accès à Internet
  (sauf NTP, si cette source d'heure est choisie).
- Tant que l'appareil n'a pas été programmé par ETS, la page web et la mise à jour OTA
  **n'ont pas de mot de passe**. Définissez-en un dans ETS (Paramètres des composants →
  Modbus TCP / page web / OTA) et placez le module dans un réseau domotique isolé (VLAN).
- Modbus TCP et KNX IP (routage) n'ont pas d'authentification par conception :
  n'exposez jamais le module directement sur Internet.
- Ne flashez que les fichiers des releases officielles de ce dépôt.
