#!/usr/bin/env python3
"""
Générateur unique pour le projet kincony-nx-knx (Kincony N10 / N20 / N30 / N60).

Produit, à partir de la même description :
  - knx/KinconyNx-KNX.xml           application ETS (KNX XML, à signer en .knxprod)
  - src/knxprod.h                   offsets paramètres + numéros d'objets pour le firmware
  - src/version.h                   version du firmware (fichier VERSION)
  - homeassistant/nXX_modbus.yaml   configuration Modbus TCP Home Assistant, un fichier par modèle

Ainsi les offsets mémoire ETS et ceux lus par le firmware ne peuvent pas diverger.
Usage :  python3 tools/gen_knx.py
"""
from pathlib import Path
from xml.sax.saxutils import escape, quoteattr

ROOT = Path(__file__).resolve().parent.parent

# ---------------------------------------------------------------- identité ----
MANU = "M-00FA"            # fabricant "OpenKNX / KNX Association" (usage communautaire)
OPENKNX_ID = 0xEE          # identifiant privé : à remplacer par un ID réservé si publication
APP_NUMBER = 0x60          # n° d'application dans l'espace OPENKNX_ID
APP_VERSION = 0x03         # incrémenter à chaque modification de la structure ETS
APPNUM16 = (OPENKNX_ID << 8) | APP_NUMBER
AID = f"{MANU}_A-{APPNUM16:04X}-{APP_VERSION:02X}-0000"
HW_SERIAL = f"{APPNUM16:04X}"
HW_ID = f"{MANU}_H-{HW_SERIAL}-1"
HP_ID = f"{HW_ID}_HP-{APPNUM16:04X}-{APP_VERSION:02X}-0000"
ORDER = "KINCONY-NX"
PROD_ID = f"{HW_ID}_P-{ORDER.replace('-', '.2D')}"
LANG = "fr-FR"

NB_CHIPS = 6
CH_PER_CHIP = 10
NB_CH = NB_CHIPS * CH_PER_CHIP
NAME_LEN = 30              # nom de circuit (octets UTF-8)

# ------------------------------------------------------- types de paramètres --
PTYPES = {}


def ptype_enum(name, items, bits=8):
    PTYPES[name] = ("enum", bits, items)


def ptype_num(name, bits, lo, hi, signed=False):
    PTYPES[name] = ("num", bits, (lo, hi, signed))


def ptype_text(name, chars):
    PTYPES[name] = ("text", chars * 8, None)


def ptype_check(name):
    PTYPES[name] = ("check", 8, None)


def ptype_ip(name, kind="HostAddress"):
    PTYPES[name] = ("ip", 32, kind)


def ptype_bigtext(name, bits):
    # texte sans mémoire dans l'appareil (champ de travail des outils ETS)
    PTYPES[name] = ("text", bits, None)


ptype_enum("YesNo", [(0, "Non"), (1, "Oui")])
ptype_check("Check")
MODELS = [(0, "Détection automatique"), (1, "N10 – 10 circuits"), (2, "N20 – 20 circuits"),
          (3, "N30 – 30 circuits"), (6, "N60 – 60 circuits")]
ptype_enum("Model", MODELS)
ptype_enum("EnergyFmt", [(0, "Flottant kWh (firmware ARM V20_260305SP et +)"),
                         (1, "Entier kWh (ancien firmware ARM)")])
ptype_enum("BidirCT", [(0, "Ne pas modifier"), (1, "Désactivé"), (2, "Activé")])
ptype_enum("ChMode", [(0, "Réglages par défaut"), (1, "Réglages personnalisés")])
ptype_num("Seconds8", 8, 0, 255)
ptype_num("Minutes8", 8, 0, 255)
ptype_num("U16", 16, 0, 65535)
ptype_num("Rate8", 8, 1, 100)
ptype_text("ChName", NAME_LEN)
ptype_text("Text16", 16)
ptype_text("Text24", 24)
ptype_text("Text32", 32)
ptype_ip("IPv4")
ptype_ip("IPMask", "SubnetMask")
ptype_ip("IPGateway", "GatewayAddress")
ptype_enum("OnOff", [(0, "Désactivé"), (1, "Activé")])
ptype_enum("WifiMode", [(0, "Désactivé"), (1, "Secours si Ethernet absent"), (2, "Toujours actif (en plus d'Ethernet)")])
ptype_enum("IpMode", [(0, "DHCP"), (1, "Adresse fixe")])
ptype_enum("TimeSrc", [(0, "Aucune"), (1, "Objet KNX date/heure"), (2, "Serveur NTP")])
ptype_enum("Rotation", [(0, "Normale"), (1, "Retournée (180°)")])
ptype_enum("SdContent", [(0, "Totaux par puce"), (1, "Totaux + chaque circuit")])
ptype_enum("LoraFreq", [(0, "433,175 MHz"), (1, "433,920 MHz"), (2, "434,665 MHz"),
                        (3, "868,100 MHz"), (4, "868,300 MHz"), (5, "869,525 MHz")])
ptype_enum("LoraSF", [(v, f"SF{v}") for v in range(7, 13)])
ptype_enum("LoraBW", [(0, "62,5 kHz"), (1, "125 kHz"), (2, "250 kHz")])
ptype_enum("LoraContent", [(0, "Totaux"), (1, "Totaux + puces"), (2, "Totaux + puces + circuits")])
ptype_num("LoraPower", 8, 2, 20)
ptype_num("U8", 8, 0, 255)
ptype_num("S16", 16, -500, 500, signed=True)
ptype_enum("I2cSensor", [(0, "Aucun"), (1, "Détection automatique"), (2, "SHT3x (0x44)"),
                         (3, "SHT4x (0x44)"), (4, "AHT10/AHT20 (0x38)")])
ptype_enum("GpioMode", [(0, "Inutilisée"), (1, "Entrée binaire"), (2, "Sortie (commutation)")])
ptype_enum("GpioStart", [(0, "Désactivée"), (1, "Activée"), (2, "Dernier état")])
# outils ETS (import des noms, export / import de configuration)
ptype_bigtext("ToolInput", 1048568)      # taille maximale acceptée par ETS
ptype_bigtext("ToolResult", 262144)
ptype_num("ChStart", 8, 1, 60)
ptype_enum("ExportScope", [(0, "Seulement les paramètres modifiés"), (1, "Tous les paramètres")])

# -------------------------------------------------------------- paramètres ----
PARAMS = []          # dict(id, name, type, text, default, offset, size_bytes)
_offset = 0
_pid = 0


def param(name, ptype, text, default):
    global _offset, _pid
    _pid += 1
    kind, bits, _ = PTYPES[ptype]
    size = max(1, bits // 8)
    p = dict(id=_pid, name=name, type=ptype, text=text, default=default,
             offset=_offset, size=size)
    _offset += size
    PARAMS.append(p)
    return p


# Général
G = {}
G["Model"] = param("Model", "Model", "Modèle Kincony", 0)
G["StartupDelay"] = param("StartupDelay", "Seconds8", "Délai au démarrage (s)", 5)
G["Heartbeat"] = param("Heartbeat", "Minutes8", "Envoi cyclique « En service » (min, 0 = jamais)", 5)
G["EnergyFmt"] = param("EnergyFmt", "EnergyFmt", "Format des registres d'énergie", 0)
G["BidirCT"] = param("BidirCT", "BidirCT", "Mode CT bidirectionnel (registre 30)", 0)
G["MinInterval"] = param("MinInterval", "Seconds8", "Intervalle minimal entre deux envois d'un même objet (s)", 2)
G["MaxRate"] = param("MaxRate", "Rate8", "Débit maximal sur le bus (télégrammes/s)", 20)
G["DefCurThr"] = param("DefCurThr", "U16", "Défaut – envoi courant sur variation de (mA, 0 = non)", 200)
G["DefPowThr"] = param("DefPowThr", "U16", "Défaut – envoi puissance sur variation de (W, 0 = non)", 50)
G["DefEnThr"] = param("DefEnThr", "U16", "Défaut – envoi énergie sur variation de (Wh, 0 = non)", 100)
G["DefCycle"] = param("DefCycle", "U16", "Défaut – envoi cyclique (s, 0 = non)", 300)
G["TotPowThr"] = param("TotPowThr", "U16", "Puissance totale – envoi sur variation de (W, 0 = non)", 100)
G["KoHeartbeat"] = param("KoHeartbeat", "Check", "Objet « En service »", 1)
G["KoResetAll"] = param("KoResetAll", "Check", "Objet « RAZ énergie – tous les circuits »", 0)
G["KoCommErr"] = param("KoCommErr", "Check", "Objet « Défaut communication mesure »", 1)
G["KoTotal"] = param("KoTotal", "Check", "Objet « Puissance totale »", 1)
G["TotCycle"] = param("TotCycle", "U16", "Puissance totale – envoi cyclique (s, 0 = non)", 60)

X = {}


def xp(key, ptype, text, default):
    X[key] = param(key, ptype, text, default)


# Réseau
xp("IpMode", "IpMode", "Adresse IP (Ethernet)", 0)
xp("IpAddr", "IPv4", "Adresse IP", "192.168.1.60")
xp("IpMask", "IPMask", "Masque de sous-réseau", "255.255.255.0")
xp("IpGw", "IPGateway", "Passerelle", "192.168.1.1")
xp("IpDns", "IPv4", "Serveur DNS", "192.168.1.1")
xp("Hostname", "Text24", "Nom d'hôte (mDNS)", "kincony-nx")
xp("WifiMode", "WifiMode", "Wi-Fi (identifiants saisis sur la page web)", 0)
# Services
xp("MbEnable", "OnOff", "Serveur Modbus TCP", 1)
xp("MbPort", "U16", "Port Modbus TCP", 502)
xp("WebEnable", "OnOff", "Page web d'état et de réglage", 1)
xp("WebPass", "Text16", "Mot de passe page web et OTA (utilisateur admin, vide = aucun)", "")
xp("OtaEnable", "OnOff", "Mise à jour réseau (page web /update et ArduinoOTA)", 1)
# Heure
xp("TimeSrc", "TimeSrc", "Source de l'heure (horodatage carte SD)", 0)
xp("NtpServer", "Text32", "Serveur NTP", "pool.ntp.org")
# OLED
xp("OledEnable", "OnOff", "Écran OLED", 1)
xp("OledRot", "Rotation", "Orientation", 0)
xp("OledContrast", "U8", "Contraste (0…255)", 128)
xp("OledTimeout", "Minutes8", "Extinction après (min, 0 = jamais)", 0)
# SD
xp("SdEnable", "OnOff", "Enregistrement sur carte SD", 0)
xp("SdInterval", "Minutes8", "Intervalle d'enregistrement (min)", 15)
xp("SdContent", "SdContent", "Contenu", 1)
xp("SdKeep", "U16", "Nombre maximal de fichiers journaliers conservés", 365)
# LoRa
xp("LoraEnable", "OnOff", "Émission LoRa", 0)
xp("LoraFreq", "LoraFreq", "Fréquence (selon le module monté)", 0)
xp("LoraSF", "LoraSF", "Facteur d'étalement", 9)
xp("LoraBW", "LoraBW", "Bande passante", 1)
xp("LoraPower", "LoraPower", "Puissance d'émission (dBm, max légal 10 dBm à 433 MHz en Europe)", 10)
xp("LoraSync", "U8", "Mot de synchronisation (0x12 = privé)", 0x12)
xp("LoraInterval", "U16", "Intervalle d'émission (s)", 60)
xp("LoraContent", "LoraContent", "Contenu des trames", 0)
# I2C
xp("I2cSensor", "I2cSensor", "Capteur température/humidité sur le port I2C", 0)
xp("I2cTempOff", "S16", "Correction température (0,1 °C)", 0)
xp("I2cTempThr", "U16", "Température – envoi sur variation de (0,1 °C, 0 = non)", 5)
xp("I2cHumThr", "U16", "Humidité – envoi sur variation de (%, 0 = non)", 2)
xp("I2cCycle", "U16", "Envoi cyclique (s, 0 = non)", 300)
# objets des fonctions
xp("KoEth", "Check", "Objet « Ethernet connecté »", 0)
xp("KoWifi", "Check", "Objet « Wi-Fi connecté »", 0)
xp("KoSdErr", "Check", "Objet « Carte SD en erreur »", 0)
xp("KoLoraSend", "Check", "Objet « LoRa – émettre maintenant »", 0)
xp("KoI2cTemp", "Check", "Objet « Température »", 1)
xp("KoI2cHum", "Check", "Objet « Humidité »", 1)
# GPIO
for g in (15, 16):
    xp(f"G{g}Mode", "GpioMode", "Fonction", 0)
    xp(f"G{g}Invert", "YesNo", "Inverser", 0)
    xp(f"G{g}Pullup", "YesNo", "Résistance de rappel interne (pas de pull-up sur la carte)", 1)
    xp(f"G{g}Debounce", "U16", "Anti-rebond (ms)", 50)
    xp(f"G{g}Cycle", "U16", "Envoi cyclique de l'état (s, 0 = non)", 0)
    xp(f"G{g}Start", "GpioStart", "État au démarrage", 0)

CHIP = []
for c in range(1, NB_CHIPS + 1):
    d = {}
    d["Active"] = param(f"Chip{c}Active", "YesNo", "Puce active", 1)
    d["VoltThr"] = param(f"Chip{c}VoltThr", "U16", "Tension – envoi sur variation de (0,1 V, 0 = non)", 20)
    d["FreqThr"] = param(f"Chip{c}FreqThr", "U16", "Fréquence – envoi sur variation de (0,01 Hz, 0 = non)", 10)
    d["TempThr"] = param(f"Chip{c}TempThr", "U16", "Température – envoi sur variation de (0,1 °C, 0 = non)", 10)
    d["PfThr"] = param(f"Chip{c}PfThr", "U16", "Facteur de puissance – envoi sur variation de (0,01, 0 = non)", 5)
    d["PowThr"] = param(f"Chip{c}PowThr", "U16", "Puissance de la puce – envoi sur variation de (W, 0 = non)", 50)
    d["EnThr"] = param(f"Chip{c}EnThr", "U16", "Énergie de la puce – envoi sur variation de (Wh, 0 = non)", 100)
    d["Cycle"] = param(f"Chip{c}Cycle", "U16", "Envoi cyclique des valeurs de la puce (s, 0 = non)", 300)
    d["KoVolt"] = param(f"Chip{c}KoVolt", "Check", "Objet « Tension »", 1)
    d["KoFreq"] = param(f"Chip{c}KoFreq", "Check", "Objet « Fréquence »", 0)
    d["KoTemp"] = param(f"Chip{c}KoTemp", "Check", "Objet « Température de la puce »", 0)
    d["KoPf"] = param(f"Chip{c}KoPf", "Check", "Objet « Facteur de puissance »", 0)
    d["KoEnergy"] = param(f"Chip{c}KoEnergy", "Check", "Objet « Énergie (somme puce) »", 1)
    d["KoPower"] = param(f"Chip{c}KoPower", "Check", "Objet « Puissance (somme puce) »", 1)
    d["KoReset"] = param(f"Chip{c}KoReset", "Check", "Objet « RAZ énergie puce »", 0)
    CHIP.append(d)

CH = []
for n in range(1, NB_CH + 1):
    d = {}
    d["Active"] = param(f"Ch{n}Active", "YesNo", "Circuit actif", 0)
    d["Name"] = param(f"Ch{n}Name", "ChName", "Nom du circuit", "")
    d["Mode"] = param(f"Ch{n}Mode", "ChMode", "Règles d'envoi", 0)
    d["CurThr"] = param(f"Ch{n}CurThr", "U16", "Courant – envoi sur variation de (mA, 0 = non)", 200)
    d["PowThr"] = param(f"Ch{n}PowThr", "U16", "Puissance – envoi sur variation de (W, 0 = non)", 50)
    d["EnThr"] = param(f"Ch{n}EnThr", "U16", "Énergie – envoi sur variation de (Wh, 0 = non)", 100)
    d["Cycle"] = param(f"Ch{n}Cycle", "U16", "Envoi cyclique (s, 0 = non)", 300)
    d["KoCur"] = param(f"Ch{n}KoCur", "Check", "Objet « Courant »", 1)
    d["KoPow"] = param(f"Ch{n}KoPow", "Check", "Objet « Puissance »", 1)
    d["KoEn"] = param(f"Ch{n}KoEn", "Check", "Objet « Énergie »", 1)
    d["KoReset"] = param(f"Ch{n}KoReset", "Check", "Objet « RAZ énergie »", 0)
    CH.append(d)

PARAM_SIZE = _offset

# Paramètres « virtuels » des outils : enregistrés dans le projet ETS, jamais envoyés à l'appareil
VPARAMS = []


def vparam(name, ptype, text, default):
    global _pid
    _pid += 1
    p = dict(id=_pid, name=name, type=ptype, text=text, default=default, virtual=True)
    VPARAMS.append(p)
    return p


T = {}
T["NamesInput"] = vparam("ToolNamesInput", "ToolInput", "Noms à importer (séparés par ;)", "")
T["NamesStart"] = vparam("ToolNamesStart", "ChStart", "Premier circuit de la liste", 1)
T["NamesActivate"] = vparam("ToolNamesActivate", "YesNo", "Activer les circuits nommés", 1)
T["NamesResult"] = vparam("ToolNamesResult", "ToolResult", "Compte rendu", "")
T["ExportScope"] = vparam("ToolExportScope", "ExportScope", "Contenu de l'export", 0)
T["ExportNet"] = vparam("ToolExportNet", "YesNo", "Inclure le réseau et le mot de passe (même appareil uniquement)", 0)
T["ExportOutput"] = vparam("ToolExportOutput", "ToolInput", "Chaîne de configuration", "")
T["ExportResult"] = vparam("ToolExportResult", "ToolResult", "Compte rendu", "")
T["ImportInput"] = vparam("ToolImportInput", "ToolInput", "Chaîne de configuration à importer", "")
T["ImportResult"] = vparam("ToolImportResult", "ToolResult", "Compte rendu", "")

# Réglages propres à un appareil, exclus de l'export par défaut
NETWORK_KEYS = ["IpMode", "IpAddr", "IpMask", "IpGw", "IpDns", "Hostname", "WifiMode", "WebPass"]

# ------------------------------------------------------ objets de communication
# (numéro, nom, texte, fonction, taille, dpt, flags)  flags : C R W T U I
DPT = {
    "1.001": ("1 Bit", "DPST-1-1"), "1.017": ("1 Bit", "DPST-1-17"),
    "9.007": ("2 Bytes", "DPST-9-7"), "19.001": ("8 Bytes", "DPST-19-1"),
    "1.002": ("1 Bit", "DPST-1-2"), "1.005": ("1 Bit", "DPST-1-5"), "1.015": ("1 Bit", "DPST-1-15"),
    "9.001": ("2 Bytes", "DPST-9-1"), "13.010": ("4 Bytes", "DPST-13-10"),
    "14.019": ("4 Bytes", "DPST-14-19"), "14.027": ("4 Bytes", "DPST-14-27"),
    "14.033": ("4 Bytes", "DPST-14-33"), "14.056": ("4 Bytes", "DPST-14-56"),
    "14.057": ("4 Bytes", "DPST-14-57"),
}
OUT = "CRT"     # sortie : communication, lecture, transmission
IN = "CW"       # entrée : communication, écriture

KO = []


def ko(num, name, text, func, dpt, flags):
    KO.append(dict(num=num, name=name, text=text, func=func, dpt=dpt, flags=flags))
    return num


KO_HEARTBEAT = ko(1, "Heartbeat", "En service", "Sortie", "1.002", OUT)
KO_RESET_ALL = ko(2, "ResetAll", "RAZ énergie – tous les circuits", "Entrée", "1.015", IN)
KO_COMM_ERR = ko(3, "CommError", "Défaut communication mesure", "Sortie", "1.005", OUT)
KO_TOTAL_POW = ko(4, "TotalPower", "Puissance totale", "Sortie", "14.056", OUT)

XKO = {}
XKO["EthLink"] = ko(70, "EthLink", "Ethernet connecté", "Sortie", "1.002", OUT)
XKO["WifiLink"] = ko(71, "WifiLink", "Wi-Fi connecté", "Sortie", "1.002", OUT)
XKO["DateTime"] = ko(72, "DateTime", "Date et heure", "Entrée", "19.001", IN)
XKO["SdError"] = ko(73, "SdError", "Carte SD absente ou en erreur", "Sortie", "1.005", OUT)
XKO["LoraSend"] = ko(74, "LoraSend", "LoRa – émettre maintenant", "Entrée", "1.017", IN)
XKO["I2cTemp"] = ko(75, "I2cTemp", "Capteur I2C – température", "Sortie", "9.001", OUT)
XKO["I2cHum"] = ko(76, "I2cHum", "Capteur I2C – humidité", "Sortie", "9.007", OUT)
XKO["G15State"] = ko(77, "G15State", "GPIO 15 – état", "Sortie", "1.001", OUT)
XKO["G15Cmd"] = ko(78, "G15Cmd", "GPIO 15 – commande", "Entrée", "1.001", IN)
XKO["G16State"] = ko(79, "G16State", "GPIO 16 – état", "Sortie", "1.001", OUT)
XKO["G16Cmd"] = ko(80, "G16Cmd", "GPIO 16 – commande", "Entrée", "1.001", IN)

CHIP_KO_BASE, CHIP_KO_STEP = 10, 10
CHIP_KO = ["Voltage", "Frequency", "Temperature", "PowerFactor", "Energy", "Power", "Reset"]
CHIP_KO_DEF = {
    "Voltage": ("Tension", "Sortie", "14.027", OUT),
    "Frequency": ("Fréquence", "Sortie", "14.033", OUT),
    "Temperature": ("Température", "Sortie", "9.001", OUT),
    "PowerFactor": ("Facteur de puissance", "Sortie", "14.057", OUT),
    "Energy": ("Énergie (somme puce)", "Sortie", "13.010", OUT),
    "Power": ("Puissance (somme puce)", "Sortie", "14.056", OUT),
    "Reset": ("RAZ énergie puce", "Entrée", "1.015", IN),
}
for c in range(1, NB_CHIPS + 1):
    for i, k in enumerate(CHIP_KO):
        t, f, dpt, fl = CHIP_KO_DEF[k]
        ko(CHIP_KO_BASE + (c - 1) * CHIP_KO_STEP + i, f"Chip{c}{k}", f"Puce {c} – {t}", f, dpt, fl)

CH_KO_BASE, CH_KO_STEP = 100, 4
CH_KO = ["Current", "Power", "Energy", "Reset"]
CH_KO_DEF = {
    "Current": ("Courant", "Sortie", "14.019", OUT),
    "Power": ("Puissance", "Sortie", "14.056", OUT),
    "Energy": ("Énergie", "Sortie", "13.010", OUT),
    "Reset": ("RAZ énergie", "Entrée", "1.015", IN),
}
for n in range(1, NB_CH + 1):
    for i, k in enumerate(CH_KO):
        t, f, dpt, fl = CH_KO_DEF[k]
        ko(CH_KO_BASE + (n - 1) * CH_KO_STEP + i, f"Ch{n}{k}", f"Circuit {n} – {t}", f, dpt, fl)

KO_BY_NUM = {k["num"]: k for k in KO}


# ===================================================================== XML ====
def pt_id(name):
    return f"{AID}_PT-{name}"


def p_id(p):
    return f"{AID}_P-{p['id']}"


def pr_id(p):
    return f"{AID}_P-{p['id']}_R-{p['id']}"


def o_id(n):
    return f"{AID}_O-{n}"


def or_id(n):
    return f"{AID}_O-{n}_R-{n}"


def a(v):
    return quoteattr(str(v))


def xml_ptypes():
    out = []
    for name, (kind, bits, extra) in PTYPES.items():
        out.append(f'              <ParameterType Id={a(pt_id(name))} Name={a(name)}>')
        if kind == "enum":
            out.append(f'                <TypeRestriction Base="Value" SizeInBit="{bits}">')
            for i, (val, txt) in enumerate(extra):
                out.append(f'                  <Enumeration Text={a(txt)} Value="{val}" '
                           f'Id={a(pt_id(name) + "_EN-" + str(val))} DisplayOrder="{i}" />')
            out.append('                </TypeRestriction>')
        elif kind == "num":
            lo, hi, signed = extra
            t = "signedInt" if signed else "unsignedInt"
            out.append(f'                <TypeNumber SizeInBit="{bits}" Type="{t}" '
                       f'minInclusive="{lo}" maxInclusive="{hi}" />')
        elif kind == "check":
            out.append(f'                <TypeNumber SizeInBit="{bits}" Type="unsignedInt" '
                       f'minInclusive="0" maxInclusive="1" UIHint="CheckBox" />')
        elif kind == "ip":
            out.append(f'                <TypeIPAddress AddressType="{extra}" />')
        else:
            out.append(f'                <TypeText SizeInBit="{bits}" />')
        out.append('              </ParameterType>')
    return out


def xml_params():
    out = []
    for p in VPARAMS:
        out.append(f'              <Parameter Id={a(p_id(p))} Name={a(p["name"])} '
                   f'ParameterType={a(pt_id(p["type"]))} Text={a(p["text"])} Value={a(p["default"])} />')
    for p in PARAMS:
        out.append(f'              <Parameter Id={a(p_id(p))} Name={a(p["name"])} '
                   f'ParameterType={a(pt_id(p["type"]))} Text={a(p["text"])} Value={a(p["default"])}>')
        out.append(f'                <Memory CodeSegment="{AID}_RS-04-00000" Offset="{p["offset"]}" BitOffset="0" />')
        out.append('              </Parameter>')
    return out


def xml_paramrefs():
    return [f'              <ParameterRef Id={a(pr_id(p))} RefId={a(p_id(p))} />' for p in VPARAMS + PARAMS]


def flag(fl, c):
    return "Enabled" if c in fl else "Disabled"


def xml_kos():
    out = []
    for k in KO:
        size, dpst = DPT[k["dpt"]]
        out.append(
            f'              <ComObject Id={a(o_id(k["num"]))} Name={a(k["name"])} Text={a(k["text"])} '
            f'Number="{k["num"]}" FunctionText={a(k["func"])} ObjectSize="{size}" '
            f'ReadFlag="{flag(k["flags"], "R")}" WriteFlag="{flag(k["flags"], "W")}" '
            f'CommunicationFlag="{flag(k["flags"], "C")}" TransmitFlag="{flag(k["flags"], "T")}" '
            f'UpdateFlag="Disabled" ReadOnInitFlag="Disabled" DatapointType="{dpst}" />')
    return out


def xml_korefs():
    out = []
    for k in KO:
        n = k["num"]
        extra = ""
        if n >= CH_KO_BASE:
            ch = (n - CH_KO_BASE) // CH_KO_STEP + 1
            what = CH_KO_DEF[CH_KO[(n - CH_KO_BASE) % CH_KO_STEP]][0]
            extra = (f' Text={a("Circuit " + str(ch) + " {{0: }} – " + what)}'
                     f' TextParameterRefId={a(pr_id(CH[ch - 1]["Name"]))}')
        out.append(f'              <ComObjectRef Id={a(or_id(n))} RefId={a(o_id(n))}{extra} />')
    return out


def prr(p, ind):
    return f'{ind}<ParameterRefRef RefId={a(pr_id(p))} />'


def korr(n, ind):
    return f'{ind}<ComObjectRefRef RefId={a(or_id(n))} />'


# ---------------------------------------------------------------- Dynamic --
# Éléments de page :
#   ("p", param)  ("sep", texte)  ("ko", n°)  ("when", param, "valeurs", [éléments])
# Chaque paramètre et chaque objet ne doit apparaître qu'une fois (contrôlé par check_unique).
def P(x):
    return ("p", x)


def W(param_, vals, items):
    return ("when", param_, vals, items)


def K(n):
    return ("ko", n)


def SEP(t, hint=None):
    return ("sep", t, hint)


_btn = [0]


def BTN(text, handler, **ctx):
    return ("btn", text, handler, ctx)


def page_general():
    return [
        P(G["Model"]), P(G["StartupDelay"]), P(G["EnergyFmt"]), P(G["BidirCT"]),
        P(G["MinInterval"]), P(G["MaxRate"]),
        SEP("Règles d'envoi par défaut des circuits"),
        P(G["DefCurThr"]), P(G["DefPowThr"]), P(G["DefEnThr"]), P(G["DefCycle"]),
        SEP("Objets généraux"),
        P(G["KoHeartbeat"]), W(G["KoHeartbeat"], "1", [P(G["Heartbeat"]), K(KO_HEARTBEAT)]),
        P(G["KoCommErr"]), W(G["KoCommErr"], "1", [K(KO_COMM_ERR)]),
        P(G["KoResetAll"]), W(G["KoResetAll"], "1", [K(KO_RESET_ALL)]),
        P(G["KoTotal"]), W(G["KoTotal"], "1", [P(G["TotPowThr"]), P(G["TotCycle"]), K(KO_TOTAL_POW)]),
    ]


def page_network():
    return [
        SEP("Ethernet (W5500). La communication KNX IP passe toujours par Ethernet."),
        P(X["IpMode"]), W(X["IpMode"], "1", [P(X["IpAddr"]), P(X["IpMask"]), P(X["IpGw"]), P(X["IpDns"])]),
        P(X["Hostname"]),
        P(X["KoEth"]), W(X["KoEth"], "1", [K(XKO["EthLink"])]),
        SEP("Wi-Fi : Modbus TCP, page web et OTA uniquement. SSID et mot de passe sur la page web."),
        P(X["WifiMode"]),
        W(X["WifiMode"], "1 2", [P(X["KoWifi"]), W(X["KoWifi"], "1", [K(XKO["WifiLink"])])]),
    ]


def page_time():
    return [
        P(X["TimeSrc"]),
        W(X["TimeSrc"], "1", [K(XKO["DateTime"])]),
        W(X["TimeSrc"], "2", [P(X["NtpServer"])]),
    ]


def page_tools():
    return [
        SEP("Importer les noms des circuits", "Headline"),
        SEP("Dans Excel, rassemblez les noms sur une seule ligne, par exemple : =JOINDRE.TEXTE(\";\";FAUX;F2:F61) "
            "(en anglais : TEXTJOIN). Copiez le résultat, collez-le ci-dessous puis cliquez sur « Importer les noms ». "
            f"Un nom vide laisse le circuit inchangé ; un nom trop long est raccourci à {NAME_LEN} octets "
            "(les lettres accentuées comptent pour 2)."),
        P(T["NamesInput"]), P(T["NamesStart"]), P(T["NamesActivate"]),
        BTN("Importer les noms", "kxBtnImportNames", p_input=T["NamesInput"], p_start=T["NamesStart"],
            p_activate=T["NamesActivate"], p_result=T["NamesResult"]),
        P(T["NamesResult"]),
        SEP("", "HorizontalRuler"),
        SEP("Sauvegarder la configuration", "Headline"),
        SEP("Produit une chaîne de texte à conserver dans un fichier. Elle permet de restaurer ces réglages, "
            "ou de les recopier dans un autre Kincony N10 à N60. Les objets de groupe et leurs adresses ne sont pas inclus."),
        P(T["ExportScope"]), P(T["ExportNet"]),
        BTN("Exporter", "kxBtnExport", p_all=T["ExportScope"], p_network=T["ExportNet"],
            p_output=T["ExportOutput"], p_result=T["ExportResult"]),
        P(T["ExportOutput"]), P(T["ExportResult"]),
        SEP("", "HorizontalRuler"),
        SEP("Restaurer une configuration", "Headline"),
        SEP("Collez une chaîne produite par « Exporter », puis cliquez sur « Importer ». Les paramètres présents "
            "dans la chaîne remplacent les réglages actuels ; les autres ne changent pas. Pensez à enregistrer "
            "le projet ETS avant : l'annulation d'ETS ne couvre pas toujours une importation complète.", "Information"),
        P(T["ImportInput"]),
        BTN("Importer", "kxBtnImport", p_input=T["ImportInput"], p_result=T["ImportResult"]),
        P(T["ImportResult"]),
    ]


def component_pages():
    gpio = []
    for g in (15, 16):
        gpio += [
            SEP(f"GPIO {g}"),
            P(X[f"G{g}Mode"]),
            W(X[f"G{g}Mode"], "1 2", [P(X[f"G{g}Invert"]), K(XKO[f"G{g}State"])]),
            W(X[f"G{g}Mode"], "1", [P(X[f"G{g}Pullup"]), P(X[f"G{g}Debounce"]), P(X[f"G{g}Cycle"])]),
            W(X[f"G{g}Mode"], "2", [P(X[f"G{g}Start"]), K(XKO[f"G{g}Cmd"])]),
        ]
    return [
        ("Services", "Modbus TCP, web, OTA", [
            P(X["MbEnable"]), W(X["MbEnable"], "1", [P(X["MbPort"])]),
            P(X["WebEnable"]), P(X["OtaEnable"]), P(X["WebPass"]),
            SEP("Le firmware n'utilise aucun service cloud : aucune donnée n'est envoyée hors du réseau local."),
        ]),
        ("Oled", "Écran OLED", [
            P(X["OledEnable"]),
            W(X["OledEnable"], "1", [P(X["OledRot"]), P(X["OledContrast"]), P(X["OledTimeout"])]),
        ]),
        ("Sd", "Carte SD", [
            P(X["SdEnable"]),
            W(X["SdEnable"], "1", [P(X["SdInterval"]), P(X["SdContent"]), P(X["SdKeep"]),
                                   P(X["KoSdErr"]), W(X["KoSdErr"], "1", [K(XKO["SdError"])])]),
        ]),
        ("Lora", "LoRa", [
            P(X["LoraEnable"]),
            W(X["LoraEnable"], "1", [P(X["LoraFreq"]), P(X["LoraSF"]), P(X["LoraBW"]), P(X["LoraPower"]),
                                     P(X["LoraSync"]), P(X["LoraInterval"]), P(X["LoraContent"]),
                                     P(X["KoLoraSend"]), W(X["KoLoraSend"], "1", [K(XKO["LoraSend"])])]),
        ]),
        ("I2c", "Capteur I2C", [
            P(X["I2cSensor"]),
            W(X["I2cSensor"], "1 2 3 4", [
                P(X["I2cTempOff"]), P(X["I2cCycle"]),
                P(X["KoI2cTemp"]), W(X["KoI2cTemp"], "1", [P(X["I2cTempThr"]), K(XKO["I2cTemp"])]),
                P(X["KoI2cHum"]), W(X["KoI2cHum"], "1", [P(X["I2cHumThr"]), K(XKO["I2cHum"])]),
            ]),
        ]),
        ("Gpio", "GPIO 15 et 16", gpio),
        ("Rs485", "RS485", [
            SEP("Le port RS485 est câblé sur le processeur de mesure (ARM), pas sur l'ESP32 : "
                "il reste actif en Modbus RTU esclave quel que soit ce firmware."),
            SEP("Ses réglages (adresse, vitesse) se font avec le logiciel PC Kincony ou par Modbus TCP "
                "(requêtes relayées vers l'ARM)."),
        ]),
    ]


def chip_page(c):
    d = CHIP[c - 1]
    ko = lambda i: K(CHIP_KO_BASE + (c - 1) * CHIP_KO_STEP + i)
    return [
        P(d["Active"]),
        W(d["Active"], "1", [
            P(d["Cycle"]),
            P(d["KoVolt"]), W(d["KoVolt"], "1", [P(d["VoltThr"]), ko(0)]),
            P(d["KoFreq"]), W(d["KoFreq"], "1", [P(d["FreqThr"]), ko(1)]),
            P(d["KoTemp"]), W(d["KoTemp"], "1", [P(d["TempThr"]), ko(2)]),
            P(d["KoPf"]), W(d["KoPf"], "1", [P(d["PfThr"]), ko(3)]),
            P(d["KoEnergy"]), W(d["KoEnergy"], "1", [P(d["EnThr"]), ko(4)]),
            P(d["KoPower"]), W(d["KoPower"], "1", [P(d["PowThr"]), ko(5)]),
            P(d["KoReset"]), W(d["KoReset"], "1", [ko(6)]),
        ]),
    ]


def circuit_page(n):
    q = CH[n - 1]
    ko = lambda i: K(CH_KO_BASE + (n - 1) * CH_KO_STEP + i)
    return [
        P(q["Active"]),
        W(q["Active"], "1", [
            P(q["Name"]),
            P(q["KoCur"]), W(q["KoCur"], "1", [ko(0)]),
            P(q["KoPow"]), W(q["KoPow"], "1", [ko(1)]),
            P(q["KoEn"]), W(q["KoEn"], "1", [ko(2)]),
            P(q["KoReset"]), W(q["KoReset"], "1", [ko(3)]),
            P(q["Mode"]),
            W(q["Mode"], "1", [
                W(q["KoCur"], "1", [P(q["CurThr"])]),
                W(q["KoPow"], "1", [P(q["PowThr"])]),
                W(q["KoEn"], "1", [P(q["EnThr"])]),
                P(q["Cycle"]),
            ]),
        ]),
    ]


_ids = {"pb": 0, "ps": 0}


def render_items(items, I, out):
    for it in items:
        if it[0] == "p":
            out.append(prr(it[1], I))
        elif it[0] == "sep":
            _ids["ps"] += 1
            hint = f' UIHint="{it[2]}"' if it[2] else ""
            out.append(f'{I}<ParameterSeparator Id="{AID}_PS-{_ids["ps"]}" Text={a(it[1])}{hint} />')
        elif it[0] == "btn":
            _btn[0] += 1
            _, text, handler, ctx = it
            params = "{ " + ", ".join(f'"{k}": "{v["name"]}"' for k, v in ctx.items()) + " }"
            out.append(f'{I}<Button Id="{AID}_B-{_btn[0]}" Text={a(text)} EventHandler="{handler}" '
                       f'EventHandlerParameters={a(params)} />')
        elif it[0] == "ko":
            out.append(korr(it[1], I))
        else:
            _, par, vals, sub_items = it
            out.append(f'{I}<choose ParamRefId={a(pr_id(par))}>')
            out.append(f'{I}  <when test="{vals}">')
            render_items(sub_items, I + "    ", out)
            out.append(f'{I}  </when>')
            out.append(f'{I}</choose>')


def render_block(name, text, items, I, out, text_param=None):
    _ids["pb"] += 1
    extra = f' TextParameterRefId={a(pr_id(text_param))}' if text_param else ""
    out.append(f'{I}<ParameterBlock Id="{AID}_PB-{_ids["pb"]}" Name={a(name)} Text={a(text)}{extra}>')
    render_items(items, I + "  ", out)
    out.append(f'{I}</ParameterBlock>')


def xml_dynamic():
    I = "            "
    out = [f"{I}<ChannelIndependentBlock>"]
    render_block("General", "Général", page_general(), I + "  ", out)
    render_block("Network", "Réseau", page_network(), I + "  ", out)
    render_block("Time", "Heure", page_time(), I + "  ", out)
    render_block("Tools", "Import / export", page_tools(), I + "  ", out)
    out.append(f"{I}</ChannelIndependentBlock>")

    # Groupe « Paramètres des composants »
    out.append(f'{I}<Channel Id="{AID}_CH-1" Name="Components" Number="1" Text="Paramètres des composants">')
    for name, text, items in component_pages():
        render_block(name, text, items, I + "  ", out)
    out.append(f"{I}</Channel>")

    # Un groupe par puce de comptage (ETS n'affiche que deux niveaux)
    for c in range(1, NB_CHIPS + 1):
        first = (c - 1) * CH_PER_CHIP + 1
        last = c * CH_PER_CHIP
        visible = " ".join(str(v) for v, _ in MODELS if v == 0 or v >= c)
        J = I + "  "
        out.append(f'{I}<Channel Id="{AID}_CH-{c + 1}" Name="Chip{c}" Number="{c + 1}" '
                   f'Text="Puce de comptage {c} – circuits {first} à {last}">')
        out.append(f'{J}<choose ParamRefId={a(pr_id(G["Model"]))}>')
        out.append(f'{J}  <when test="{visible}">')
        render_block(f"Chip{c}", f"Puce {c} (registres {c * 100}…{c * 100 + 67})", chip_page(c), J + "    ", out)
        out.append(f'{J}    <choose ParamRefId={a(pr_id(CHIP[c - 1]["Active"]))}>')
        out.append(f'{J}      <when test="1">')
        for n in range(first, last + 1):
            render_block(f"Ch{n}", "Circuit " + str(n) + " {{0: }}", circuit_page(n), J + "        ", out,
                         text_param=CH[n - 1]["Name"])
        out.append(f'{J}      </when>')
        out.append(f'{J}    </choose>')
        out.append(f'{J}  </when>')
        out.append(f'{J}</choose>')
        out.append(f"{I}</Channel>")
    return out


def build_xml():
    L = []
    L.append('<?xml version="1.0" encoding="utf-8"?>')
    L.append('<!-- Généré par tools/gen_knx.py – ne pas éditer à la main -->')
    L.append('<KNX xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance" '
             'xmlns:xsd="http://www.w3.org/2001/XMLSchema" CreatedBy="KNX MT" '
             'ToolVersion="5.1.255.16695" xmlns="http://knx.org/xml/project/20">')
    L.append('  <ManufacturerData>')
    L.append(f'    <Manufacturer RefId="{MANU}">')
    L.append('      <Catalog>')
    L.append(f'        <CatalogSection Id="{MANU}_CS-KINCONY" Name="Kincony" Number="KINCONY" DefaultLanguage="{LANG}">')
    L.append(f'          <CatalogItem Id="{HP_ID}_CI-{ORDER.replace("-", ".2D")}-1" Name="Kincony N10 / N20 / N30 / N60 – compteur d\'énergie (KNX IP)" '
             f'Number="1" ProductRefId="{PROD_ID}" Hardware2ProgramRefId="{HP_ID}" DefaultLanguage="{LANG}" />')
    L.append('        </CatalogSection>')
    L.append('      </Catalog>')
    L.append('      <ApplicationPrograms>')
    L.append(f'        <ApplicationProgram Id="{AID}" ApplicationNumber="{APPNUM16}" ApplicationVersion="{APP_VERSION}" '
             f'ProgramType="ApplicationProgram" MaskVersion="MV-57B0" Name="Kincony Nx Energie KNX-IP" '
             f'LoadProcedureStyle="MergedProcedure" PeiType="0" DefaultLanguage="{LANG}" '
             f'DynamicTableManagement="false" Linkable="false" MinEtsVersion="5.0">')
    L.append('          <Static>')
    L.append('            <Code>')
    L.append(f'              <RelativeSegment Id="{AID}_RS-04-00000" Name="Parameters" Offset="0" '
             f'Size="{PARAM_SIZE}" LoadStateMachine="4" />')
    L.append('            </Code>')
    L.append('            <ParameterTypes>')
    L += xml_ptypes()
    L.append('            </ParameterTypes>')
    L.append('            <Parameters>')
    L += xml_params()
    L.append('            </Parameters>')
    L.append('            <ParameterRefs>')
    L += xml_paramrefs()
    L.append('            </ParameterRefs>')
    L.append('            <ComObjectTable>')
    L += xml_kos()
    L.append('            </ComObjectTable>')
    L.append('            <ComObjectRefs>')
    L += xml_korefs()
    L.append('            </ComObjectRefs>')
    L.append('            <AddressTable MaxEntries="1000" />')
    L.append('            <AssociationTable MaxEntries="1000" />')
    L.append('            <LoadProcedures>')
    L.append('              <LoadProcedure MergeId="2">')
    L.append(f'                <LdCtrlRelSegment AppliesTo="full" LsmIdx="4" Size="{PARAM_SIZE}" Mode="0" Fill="0" />')
    L.append('              </LoadProcedure>')
    L.append('              <LoadProcedure MergeId="4">')
    L.append(f'                <LdCtrlWriteRelMem ObjIdx="4" Offset="0" Size="{PARAM_SIZE}" Verify="true" />')
    L.append('              </LoadProcedure>')
    L.append('            </LoadProcedures>')
    L.append('            <Script>' + escape(build_script()) + '</Script>')
    L.append('            <Options />')
    L.append('          </Static>')
    L.append('          <Dynamic>')
    L += xml_dynamic()
    L.append('          </Dynamic>')
    L.append('        </ApplicationProgram>')
    L.append('      </ApplicationPrograms>')
    L.append('      <Hardware>')
    L.append(f'        <Hardware Id="{HW_ID}" Name="Kincony Nx ESP32-S3" SerialNumber="{HW_SERIAL}" VersionNumber="1" '
             f'HasIndividualAddress="true" HasApplicationProgram="true" IsIPEnabled="true">')
    L.append('          <Products>')
    L.append(f'            <Product Id="{PROD_ID}" Text="Kincony N10 / N20 / N30 / N60 – compteur d\'énergie (KNX IP + Modbus TCP)" '
             f'OrderNumber="{ORDER}" IsRailMounted="true" DefaultLanguage="{LANG}">')
    # Marquage « enregistré », comme les produits OpenKNX : sans lui, ETS refuse l'import
    # (« Aucune licence valide trouvée pour tester le(s) produit(s) non enregistré(s) »).
    L.append('              <RegistrationInfo RegistrationStatus="Registered" />')
    L.append('            </Product>')
    L.append('          </Products>')
    L.append('          <Hardware2Programs>')
    L.append(f'            <Hardware2Program Id="{HP_ID}" MediumTypes="MT-5">')
    L.append(f'              <ApplicationProgramRef RefId="{AID}" />')
    L.append(f'              <RegistrationInfo RegistrationStatus="Registered" RegistrationNumber="0001/1{APP_VERSION}" />')
    L.append('            </Hardware2Program>')
    L.append('          </Hardware2Programs>')
    L.append('        </Hardware>')
    L.append('      </Hardware>')
    L.append('    </Manufacturer>')
    L.append('  </ManufacturerData>')
    L.append('</KNX>')
    return "\n".join(L) + "\n"


# ============================================================== script ETS ===
def build_script():
    import json
    data = [
        "// ---- tables générées par tools/gen_knx.py ----",
        "var kxParams = " + json.dumps([[p["name"], str(p["default"])] for p in PARAMS], ensure_ascii=False) + ";",
        "var kxNetwork = " + json.dumps({k: True for k in NETWORK_KEYS}) + ";",
        f"var kxNameLen = {NAME_LEN};",
        f"var kxChannels = {NB_CH};",
        "var kxModels = " + json.dumps({str(v): (v * CH_PER_CHIP) for v, _ in MODELS if v}) + ";",
    ]
    return "\n" + (ROOT / "tools" / "ets_script.js").read_text(encoding="utf-8") + "\n" + "\n".join(data) + "\n"


# ================================================================ header C ===
def build_header():
    H = ["// Généré par tools/gen_knx.py – ne pas éditer à la main",
         "#pragma once", "#include <stdint.h>", "",
         f"#define NX_OPENKNX_ID      0x{OPENKNX_ID:02X}",
         f"#define NX_APP_NUMBER      0x{APP_NUMBER:02X}",
         f"#define NX_APP_NUMBER16    0x{APPNUM16:04X}",
         f"#define NX_APP_VERSION     0x{APP_VERSION:02X}",
         f"#define NX_ORDER_NUMBER    \"{ORDER}\"",
         f"#define NX_PARAM_SIZE      {PARAM_SIZE}",
         f"#define NX_MAX_CHIPS        {NB_CHIPS}",
         f"#define NX_CH_PER_CHIP     {CH_PER_CHIP}",
         f"#define NX_NB_CH           {NB_CH}",
         f"#define NX_NAME_LEN        {NAME_LEN}", "",
         "// ---- paramètres généraux (offset, taille) ----"]
    for k, p in G.items():
        H.append(f"#define P_{k:<14} {p['offset']:5d}   // {p['size']} o – {p['text']}")
    H += ["", "// ---- paramètres des fonctions matérielles ----"]
    for k, p in X.items():
        H.append(f"#define P_{k:<14} {p['offset']:5d}   // {p['size']} o – {p['text']}")
    H += ["", "// ---- objets des fonctions matérielles ----"]
    for k, n in XKO.items():
        H.append(f"#define KO_{k.upper():<13} {n}")
    H += ["", "// ---- paramètres de puce : P_CHIP(c, champ), c = 0..5 ----",
          f"#define P_CHIP_BASE        {CHIP[0]['Active']['offset']}",
          f"#define P_CHIP_STEP        {CHIP[1]['Active']['offset'] - CHIP[0]['Active']['offset']}"]
    base = CHIP[0]["Active"]["offset"]
    for k, p in CHIP[0].items():
        H.append(f"#define PC_{k:<13} {p['offset'] - base:5d}   // {p['size']} o")
    H.append("#define P_CHIP(c, f)  (P_CHIP_BASE + (c) * P_CHIP_STEP + PC_##f)")
    H += ["", "// ---- paramètres de circuit : P_CH(n, champ), n = 0..59 ----",
          f"#define P_CH_BASE          {CH[0]['Active']['offset']}",
          f"#define P_CH_STEP          {CH[1]['Active']['offset'] - CH[0]['Active']['offset']}"]
    base = CH[0]["Active"]["offset"]
    for k, p in CH[0].items():
        H.append(f"#define PCH_{k:<12} {p['offset'] - base:5d}   // {p['size']} o")
    H.append("#define P_CH(n, f)    (P_CH_BASE + (n) * P_CH_STEP + PCH_##f)")
    H += ["", "// ---- objets de communication ----",
          f"#define KO_HEARTBEAT       {KO_HEARTBEAT}",
          f"#define KO_RESET_ALL       {KO_RESET_ALL}",
          f"#define KO_COMM_ERR        {KO_COMM_ERR}",
          f"#define KO_TOTAL_POWER     {KO_TOTAL_POW}",
          f"#define KO_CHIP_BASE       {CHIP_KO_BASE}",
          f"#define KO_CHIP_STEP       {CHIP_KO_STEP}"]
    for i, k in enumerate(CHIP_KO):
        H.append(f"#define KOC_{k.upper():<13} {i}")
    H.append("#define KO_CHIP(c, f)  (KO_CHIP_BASE + (c) * KO_CHIP_STEP + KOC_##f)")
    H += [f"#define KO_CH_BASE         {CH_KO_BASE}", f"#define KO_CH_STEP         {CH_KO_STEP}"]
    for i, k in enumerate(CH_KO):
        H.append(f"#define KOCH_{k.upper():<12} {i}")
    H.append("#define KO_CH(n, f)    (KO_CH_BASE + (n) * KO_CH_STEP + KOCH_##f)")
    H.append(f"#define KO_MAX             {max(KO_BY_NUM)}")
    return "\n".join(H) + "\n"


# ======================================================= Home Assistant YAML ==
def build_ha(nchips, model):
    P, p = f"Kincony {model}", model.lower()
    Y = [f"# Kincony {model} ({nchips * 10} circuits)","# Généré par tools/gen_knx.py – configuration Modbus TCP pour Home Assistant",
         f"# À inclure dans configuration.yaml :   modbus: !include {p}_modbus.yaml",
         "# Les registres sont identiques à ceux de Kincony (adresses 100…667).",
         "# Ordre des mots : poids faible en premier -> swap: word.",
         "# Énergie : format flottant (firmware ARM V20_260305SP et +).",
         "#   Pour un ancien firmware ARM (entier), remplacer data_type: float32 par uint32.",
         f"- name: kincony_{p}",
         "  type: tcp",
         "  host: kincony-nx.local   # ou l'adresse IP du module",
         "  port: 502",
         "  delay: 1",
         "  timeout: 5",
         "  sensors:"]

    def s(name, uid, addr, dtype, unit=None, dclass=None, sclass=None, scale=None, prec=None, swap=True, interval=10):
        Y.append(f"    - name: \"{name}\"")
        Y.append(f"      unique_id: {uid}")
        Y.append("      device_address: 1")
        Y.append(f"      address: {addr}")
        Y.append("      input_type: holding")
        Y.append(f"      data_type: {dtype}")
        if swap:
            Y.append("      swap: word")
        if scale is not None:
            Y.append(f"      scale: {scale}")
        if prec is not None:
            Y.append(f"      precision: {prec}")
        if unit:
            Y.append(f"      unit_of_measurement: \"{unit}\"")
        if dclass:
            Y.append(f"      device_class: {dclass}")
        if sclass:
            Y.append(f"      state_class: {sclass}")
        Y.append(f"      scan_interval: {interval}")

    for c in range(1, nchips + 1):
        b = c * 100
        for i in range(CH_PER_CHIP):
            n = (c - 1) * CH_PER_CHIP + i + 1
            s(f"{P} circuit {n} courant", f"{p}_c{n}_current", b + 2 * i, "uint32", "A", "current", "measurement", 0.001, 3)
            s(f"{P} circuit {n} puissance", f"{p}_c{n}_power", b + 20 + 2 * i, "int32", "W", "power", "measurement", 0.1, 1)
            s(f"{P} circuit {n} énergie", f"{p}_c{n}_energy", b + 40 + 2 * i, "float32", "kWh", "energy", "total_increasing", None, 3, interval=60)
        s(f"{P} puce {c} énergie totale", f"{p}_chip{c}_energy", b + 60, "float32", "kWh", "energy", "total_increasing", None, 3, interval=60)
        s(f"{P} puce {c} tension", f"{p}_chip{c}_voltage", b + 62, "uint16", "V", "voltage", "measurement", 0.01, 1, swap=False)
        s(f"{P} puce {c} fréquence", f"{p}_chip{c}_frequency", b + 63, "uint16", "Hz", "frequency", "measurement", 0.01, 2, swap=False)
        s(f"{P} puce {c} température", f"{p}_chip{c}_temperature", b + 64, "float32", "°C", "temperature", "measurement", None, 1, interval=60)
        s(f"{P} puce {c} facteur de puissance", f"{p}_chip{c}_pf", b + 66, "float32", None, "power_factor", "measurement", None, 2)
    return "\n".join(Y) + "\n"


def check_unique(xml):
    import collections
    import re
    dyn = xml[xml.find("<Dynamic>"):]
    for tag in ("ParameterRefRef", "ComObjectRefRef"):
        dup = [k for k, v in collections.Counter(re.findall(rf'<{tag} RefId="([^"]+)"', dyn)).items() if v > 1]
        if dup:
            raise SystemExit(f"{tag} présent plusieurs fois dans Dynamic (refusé par ETS) : {dup}")


if __name__ == "__main__":
    (ROOT / "knx").mkdir(exist_ok=True)
    version = (ROOT / "VERSION").read_text().strip()
    xml = build_xml()
    check_unique(xml)
    (ROOT / "knx" / "KinconyNx-KNX.xml").write_text(xml, encoding="utf-8")
    (ROOT / "src" / "knxprod.h").write_text(build_header(), encoding="utf-8")
    (ROOT / "src" / "version.h").write_text(
        "// Généré par tools/gen_knx.py depuis le fichier VERSION\n#pragma once\n"
        f"#define FW_VERSION_STR \"{version}\"\n", encoding="utf-8")
    (ROOT / "homeassistant").mkdir(exist_ok=True)
    for nchips, model in [(1, "N10"), (2, "N20"), (3, "N30"), (6, "N60")]:
        (ROOT / "homeassistant" / f"{model.lower()}_modbus.yaml").write_text(
            build_ha(nchips, model), encoding="utf-8")
    print(f"Paramètres : {len(PARAMS)} ({PARAM_SIZE} octets) – objets : {len(KO)} (max n° {max(KO_BY_NUM)})")
