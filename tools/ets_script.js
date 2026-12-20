// Kincony Nx – scripts de l'application ETS (page « Import / export »)
// Exécutés par ETS 6 (moteur JavaScript ES5) quand on clique sur les boutons.
// Les tables kxParams / kxNetwork / kxNameLen / kxChannels / kxModels sont ajoutées
// par tools/gen_knx.py au moment de la génération : ne pas les définir ici.

var kxHeader = "KinconyNx";
var kxFormat = "1";

function kxTrim(s) {
    return String(s).replace(/^\s+|\s+$/g, "");
}

// Longueur en octets UTF-8 (le firmware lit des octets bruts)
function kxBytes(s) {
    return encodeURIComponent(s).replace(/%[0-9A-F]{2}/gi, "x").length;
}

// Coupe un nom à la taille du paramètre sans couper un caractère accentué
function kxFit(s, maxBytes) {
    var out = s;
    while (out.length > 0 && kxBytes(out) > maxBytes)
        out = out.substring(0, out.length - 1);
    return out;
}

function kxParam(device, name) {
    var p = null;
    try {
        p = device.getParameterByName(name);
    } catch (e) {
        p = null;
    }
    return p;
}

function kxSet(device, name, value) {
    var p = kxParam(device, name);
    if (p == null)
        throw new Error("paramètre inconnu");
    if (typeof p.value == "number")
        p.value = parseFloat(value);
    else
        p.value = String(value);
}

function kxModelChannels(device) {
    var m = kxParam(device, "Model");
    var v = m ? m.value : 0;
    return kxModels[v] ? kxModels[v] : kxChannels;
}

// ---------------------------------------------------------------- noms ----
// Liste séparée par « ; » (ou tabulation / retour à la ligne), à partir du circuit choisi.
function kxBtnImportNames(device, online, progress, context) {
    var input = kxParam(device, context.p_input).value;
    var start = parseInt(kxParam(device, context.p_start).value, 10);
    var activate = kxParam(device, context.p_activate).value == 1;
    var log = kxParam(device, context.p_result);
    var lines = [];
    var names = String(input).replace(/\r\n/g, "\n").split(/;|\t|\n/);
    // un « ; » final (cellule vide en fin de liste) ne compte pas
    if (names.length > 1 && kxTrim(names[names.length - 1]) == "")
        names.pop();
    if (kxTrim(input) == "") {
        log.value = "Rien à importer : collez la liste des noms dans le champ ci-dessus.";
        return;
    }
    var modelCh = kxModelChannels(device);
    var done = 0, skipped = 0, cut = 0, errors = 0, beyond = 0;
    for (var i = 0; i < names.length; i++) {
        var n = start + i;
        var name = kxTrim(names[i]);
        if (n > kxChannels) {
            lines.push("Ignoré : « " + name + " » (pas de circuit " + n + ")");
            skipped++;
            continue;
        }
        if (name == "") {
            skipped++;
            continue;
        }
        var fitted = kxFit(name, kxNameLen);
        try {
            kxSet(device, "Ch" + n + "Name", fitted);
            if (activate)
                kxSet(device, "Ch" + n + "Active", 1);
            done++;
            if (fitted != name) {
                cut++;
                lines.push("Circuit " + n + " : « " + name + " » raccourci en « " + fitted + " »");
            }
            if (n > modelCh)
                beyond++;
        } catch (e) {
            errors++;
            lines.push("Circuit " + n + " : erreur (" + e.message + ")");
        }
    }
    var head = done + " nom(s) importé(s)";
    if (skipped) head += ", " + skipped + " ignoré(s)";
    if (cut) head += ", " + cut + " raccourci(s) à " + kxNameLen + " octets";
    if (errors) head += ", " + errors + " erreur(s)";
    if (beyond) head += ". " + beyond + " circuit(s) au-delà du modèle choisi : invisibles tant que le modèle ne change pas";
    lines.unshift(head + ".");
    log.value = lines.join("\n");
}

// ------------------------------------------------------ export / import ----
function kxBtnExport(device, online, progress, context) {
    var all = kxParam(device, context.p_all).value == 1;
    var network = kxParam(device, context.p_network).value == 1;
    var out = kxParam(device, context.p_output);
    var parts = [kxHeader, kxFormat, String(kxParam(device, "Model").value)];
    var count = 0;
    for (var i = 0; i < kxParams.length; i++) {
        var name = kxParams[i][0];
        if (!network && kxNetwork[name])
            continue;
        var p = kxParam(device, name);
        if (p == null)
            continue;
        var value = String(p.value);
        if (!all && value == kxParams[i][1])
            continue;
        parts.push(name + "=" + encodeURIComponent(value));
        count++;
    }
    out.value = parts.join("|");
    var res = kxParam(device, context.p_result);
    res.value = count + " paramètre(s) exporté(s)" + (all ? "" : " (seulement ceux qui diffèrent des valeurs par défaut)") +
        (network ? "." : ". Réglages réseau et mot de passe non inclus.") +
        " Copiez la chaîne et gardez-la dans un fichier texte.";
}

function kxBtnImport(device, online, progress, context) {
    var text = kxTrim(kxParam(device, context.p_input).value);
    var res = kxParam(device, context.p_result);
    var parts = text.split("|");
    if (parts.length < 3 || parts[0] != kxHeader) {
        res.value = "Chaîne non reconnue : elle doit commencer par « " + kxHeader + "| ».";
        return;
    }
    if (parts[1] != kxFormat) {
        res.value = "Format " + parts[1] + " non pris en charge par cette version de l'application (format " + kxFormat + " attendu).";
        return;
    }
    var known = {};
    for (var k = 0; k < kxParams.length; k++)
        known[kxParams[k][0]] = true;
    var lines = [], done = 0, errors = 0, unknown = 0;
    // le modèle d'abord : il conditionne l'affichage des puces et des circuits
    var ordered = [];
    for (var i = 3; i < parts.length; i++) {
        if (parts[i].indexOf("Model=") == 0) ordered.unshift(parts[i]);
        else ordered.push(parts[i]);
    }
    for (var j = 0; j < ordered.length; j++) {
        var entry = ordered[j];
        if (entry == "")
            continue;
        var eq = entry.indexOf("=");
        if (eq < 1) {
            errors++;
            lines.push("Entrée invalide : " + entry);
            continue;
        }
        var name = entry.substring(0, eq);
        var value;
        try {
            value = decodeURIComponent(entry.substring(eq + 1));
        } catch (e) {
            errors++;
            lines.push(name + " : valeur illisible");
            continue;
        }
        if (!known[name]) {
            unknown++;
            lines.push("Ignoré (inconnu dans cette version) : " + name);
            continue;
        }
        try {
            kxSet(device, name, value);
            done++;
        } catch (e) {
            errors++;
            lines.push(name + "=" + value + " : erreur (" + e.message + ")");
        }
    }
    var head = done + " paramètre(s) importé(s)";
    if (unknown) head += ", " + unknown + " ignoré(s)";
    if (errors) head += ", " + errors + " erreur(s)";
    lines.unshift(head + ". Les paramètres absents de la chaîne n'ont pas été modifiés.");
    res.value = lines.join("\n");
}
