#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QString>

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#include "core/Library.h"
#include "core/Pack.h"
#include "core/Types.h"
#include "core/Zip.h"

using namespace sint;

namespace {

int failures = 0;

void check(bool condition, const std::string& message) {
    if (!condition) {
        ++failures;
        std::cerr << "FALLITO: " << message << std::endl;
    }
}

void testTypes() {
    check(actionName(Action::Scene1) == "Scena 1", "nome azione Scena 1");
    check(actionName(Action::Scene32) == "Scena 32", "nome azione Scena 32");
    check(actionFromName("Scena 32") == Action::Scene32, "azione da nome Scena 32");
    check(actionFromName("Pagina successiva") == Action::PageNext, "azione da nome");
    check(!actionFromName("inesistente").has_value(), "azione sconosciuta");
    check(allActionNames().size() > 40, "elenco azioni");
    check(kScenes == 32, "numero scene");
    check(sceneCc(1) == 20 && sceneCc(12) == 31 && sceneCc(13) == 33 && sceneCc(32) == 52,
          "CC selezione scena");
    check(sceneKeyCode(1) == 0x70 && sceneKeyCode(12) == 0x7B &&
              sceneKeyCode(13) == 0x170 && sceneKeyCode(24) == 0x17B &&
              sceneKeyCode(25) == 0x470 && sceneKeyCode(32) == 0x477,
          "codici tasto scene");
    check(clampInt(200, 0, 127) == 127 && clampInt(-5, 0, 127) == 0, "clampInt");
    check(defaultSettings().audio.maxPolyphony == 128, "polifonia predefinita");
    check(defaultSettings().globalTranspose == 0, "traspose globale predefinito");
    check(defaultSettings().registrations[0].scenes[0].tracks[0].transpose == 0,
          "traspose traccia predefinito");
    const AppSettings defaults = defaultSettings();
    const auto& defaultTrack = defaults.registrations[0].scenes[0].tracks[0];
    check(defaultTrack.receiveSustain && defaultTrack.receivePitchBend &&
              defaultTrack.receiveModulation,
          "controlli ricevuti predefiniti");
    AppSettings clamped = defaultSettings();
    clamped.audio.maxPolyphony = 999;
    normalizeSettings(clamped);
    check(clamped.audio.maxPolyphony == 256, "clamp polifonia superiore");
    clamped.audio.maxPolyphony = 1;
    normalizeSettings(clamped);
    check(clamped.audio.maxPolyphony == 16, "clamp polifonia inferiore");
    clamped.globalTranspose = 99;
    clamped.registrations[0].scenes[0].tracks[0].transpose = -99;
    normalizeSettings(clamped);
    check(clamped.globalTranspose == 24, "clamp traspose globale superiore");
    check(clamped.registrations[0].scenes[0].tracks[0].transpose == -24,
          "clamp traspose traccia inferiore");
    const std::string uuid1 = makeUuid();
    const std::string uuid2 = makeUuid();
    check(uuid1.size() == 36 && uuid1 != uuid2, "UUID univoci");
}

void testJsonRoundTrip() {
    AppSettings original = defaultSettings();
    original.audio.api = "WASAPI";
    original.audio.sampleRate = 44100;
    original.audio.maxPolyphony = 64;
    original.globalTranspose = -5;
    original.registrations[0].name = "Brano di prova";
    Registration second = original.registrations[0];
    second.id = makeUuid();
    second.name = "Secondo brano";
    original.registrations.push_back(second);
    original.playlists[0].items = {second.id, original.registrations[0].id};
    original.playlists[0].currentIndex = 1;
    original.registrations[0].scenes[3].tracks[7].splitLeft = 48;
    original.registrations[0].scenes[3].tracks[7].splitRight = 72;
    original.registrations[0].scenes[3].tracks[7].pan = -20;
    original.registrations[0].scenes[3].tracks[7].transpose = 7;
    original.registrations[0].scenes[3].tracks[7].receiveSustain = false;
    original.registrations[0].scenes[3].tracks[7].receivePitchBend = false;
    original.registrations[0].scenes[3].tracks[7].receiveModulation = false;
    original.registrations[0].scenes[31].name = "Scena finale";
    original.registrations[0].scenes[31].tracks[0].program = 42;
    original.activeScene = 32;
    original.bindings.push_back([]() {
        MidiBinding b;
        b.id = 999;
        b.action = actionName(Action::PageFirst);
        b.triggerType = "KEY";
        b.channel = 0;
        b.value = 0x201;
        b.consume = false;
        return b;
    }());

    const QJsonObject json = settingsToJson(original);
    AppSettings restored;
    applySettingsJson(json, restored);
    check(restored.registrations.size() == original.registrations.size(), "numero brani dopo JSON");
    check(restored.registrations[0].name == original.registrations[0].name, "nome brano dopo JSON");
    check(restored.playlists[0].items == original.playlists[0].items, "ordine playlist dopo JSON");
    check(restored.playlists[0].currentIndex == 1, "posizione playlist dopo JSON");
    const auto& t = restored.registrations[0].scenes[3].tracks[7];
    check(t.splitLeft == 48 && t.splitRight == 72 && t.pan == -20, "split/pan dopo JSON");
    check(t.transpose == 7, "traspose traccia dopo JSON");
    check(!t.receiveSustain && !t.receivePitchBend && !t.receiveModulation,
          "filtri controlli dopo JSON");
    check(restored.registrations[0].scenes[31].name == "Scena finale" &&
              restored.registrations[0].scenes[31].tracks[0].program == 42,
          "scena 32 dopo JSON");
    check(restored.activeScene == 32, "scena attiva 32 dopo JSON");
    check(restored.globalTranspose == -5, "traspose globale dopo JSON");
    check(restored.audio.sampleRate == 44100 && restored.audio.api == "WASAPI", "audio dopo JSON");
    check(restored.audio.maxPolyphony == 64, "polifonia dopo JSON");
    check(restored.bindings.size() == original.bindings.size(), "binding dopo JSON");

    // Una library.json scritta prima dell'aggiunta dei flag non li contiene.
    QJsonArray legacyScenes;
    QJsonObject legacyScene;
    QJsonArray legacyTracks;
    legacyTracks.append(QJsonObject{{QStringLiteral("enabled"), true}});
    legacyScene.insert(QStringLiteral("tracks"), legacyTracks);
    legacyScenes.append(legacyScene);
    QJsonObject legacyReg;
    legacyReg.insert(QStringLiteral("scenes"), legacyScenes);
    QJsonArray legacyRegs;
    legacyRegs.append(legacyReg);
    QJsonObject legacyRoot;
    legacyRoot.insert(QStringLiteral("registrations"), legacyRegs);
    AppSettings legacySettings;
    applySettingsJson(legacyRoot, legacySettings);
    const auto& legacyTrack = legacySettings.registrations[0].scenes[0].tracks[0];
    check(legacyTrack.receiveSustain && legacyTrack.receivePitchBend &&
              legacyTrack.receiveModulation,
          "flag assenti mantengono il comportamento storico");
}

void testZip(QTemporaryDir& dir) {
    const std::string path = (QDir(dir.path()).filePath("test.zip")).toStdString();
    std::vector<ZipEntry> entries;
    entries.push_back({"a.txt", {'c', 'i', 'a', 'o'}});
    entries.push_back({"sub/b.txt", std::vector<std::uint8_t>(5000, 0x41)});
    std::string error;
    check(writeZip(path, entries, &error), "scrittura ZIP: " + error);
    std::vector<ZipEntry> read;
    check(readZip(path, read, &error), "lettura ZIP: " + error);
    check(read.size() == 2, "numero voci ZIP");
    check(read[0].name == "a.txt" && read[0].data == entries[0].data, "contenuto a.txt");
    check(read[1].name == "sub/b.txt" && read[1].data == entries[1].data, "contenuto b.txt");
    check(sha256Hex(entries[0].data).size() == 64, "SHA-256 esadecimale");
}

void testPack(QTemporaryDir& dir) {
    AppSettings settings = defaultSettings();
    Registration& r = settings.registrations[0];
    r.name = "Brano con spartito";
    settings.globalTranspose = 3;
    r.scenes[0].tracks[0].transpose = -2;
    r.scenes[0].tracks[0].receiveSustain = false;
    const QString scorePath = QDir(dir.path()).filePath("score.txt");
    QFile f(scorePath);
    check(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "creazione file spartito di test");
    f.write("riga di prova\n");
    f.close();

    ScoreRef score;
    score.path = scorePath.toStdString();
    score.scoreId = makeUuid();
    score.kind = "TXT";
    score.linesPerPage = 40;
    score.charsPerLine = 100;
    r.score = score;

    const std::string packPath = (QDir(dir.path()).filePath("pack.scenepack")).toStdString();
    std::vector<std::string> warnings;
    std::string error;
    ExportOptions options;
    options.all = true;
    check(exportPack(packPath, settings, options, &warnings, &error), "export pack: " + error);

    PackPreview preview;
    check(inspectPack(packPath, &preview, &error), "anteprima pack: " + error);
    check(preview.registrations == 1 && preview.playlists == 1 && preview.scores == 1,
          "conteggi anteprima");

    AppSettings imported = defaultSettings();
    check(importPack(packPath, imported, ImportMode::Merge, ConflictPolicy::CreateCopy,
                     &warnings, &error), "import pack: " + error);
    check(imported.registrations.size() == 2, "conflitto crea copia");
    check(imported.registrations[1].scenes[0].tracks[0].transpose == -2,
          "traspose traccia preservato nel pack");
    check(!imported.registrations[1].scenes[0].tracks[0].receiveSustain,
          "filtro sustain preservato nel pack");
    check(imported.globalTranspose == 0, "traspose globale non importato dal pack");
    check(imported.registrations[1].score.has_value(), "spartito importato");
    const QString extracted = QString::fromStdString(imported.registrations[1].score->path);
    check(QFile::exists(extracted), "file spartito estratto: " + extracted.toStdString());
    check(!imported.registrations[1].score->sha256.empty(), "checksum spartito");

    AppSettings replaced = defaultSettings();
    check(importPack(packPath, replaced, ImportMode::Replace, ConflictPolicy::CreateCopy,
                     &warnings, &error), "import sostituisci: " + error);
    check(replaced.registrations.size() == 1, "sostituzione brani");
}

void testSceneMigration() {
    QJsonObject root = settingsToJson(defaultSettings());
    QJsonArray regs = root.value(QStringLiteral("registrations")).toArray();
    QJsonObject reg = regs.at(0).toObject();
    QJsonArray scenes = reg.value(QStringLiteral("scenes")).toArray();
    while (scenes.size() > 10) scenes.removeLast();
    reg.insert(QStringLiteral("scenes"), scenes);
    regs[0] = reg;
    root.insert(QStringLiteral("registrations"), regs);
    root.insert(QStringLiteral("activeScene"), 99);
    root.insert(QStringLiteral("bindings"), QJsonArray());

    AppSettings restored;
    applySettingsJson(root, restored);
    check(restored.activeScene == kScenes, "clamp scena attiva dopo migrazione");
    check(restored.registrations[0].scenes[9].index == 10, "scene vecchie conservate");
    check(restored.registrations[0].scenes[31].index == 32, "nuove scene aggiunte");
    check(restored.registrations[0].scenes[31].tracks[0].program == 1,
          "nuove scene inizializzate ai default");
    const auto hasBinding = [&restored](const std::string& action, const std::string& type, int value) {
        return std::any_of(restored.bindings.begin(), restored.bindings.end(),
                           [&](const MidiBinding& b) {
                               return b.action == action && b.triggerType == type && b.value == value;
                           });
    };
    check(hasBinding("Scena 32", "KEY", sceneKeyCode(32)), "binding tasto scena 32 migrato");
    check(hasBinding("Scena 32", "CC", sceneCc(32)), "binding CC scena 32 migrato");
    check(hasBinding("Scena 1", "CC", sceneCc(1)), "binding CC scena 1 migrato");

    // Uno dei profili di test aveva la mappa CC 40..71: va riscritta senza
    // lasciare il pedale sustain (CC 64) agganciato alla scena 25.
    QJsonObject interim = settingsToJson(restored);
    QJsonArray interimBindings = interim.value(QStringLiteral("bindings")).toArray();
    for (int i = 0; i < interimBindings.size(); ++i) {
        QJsonObject b = interimBindings.at(i).toObject();
        const auto action = actionFromName(b.value(QStringLiteral("action")).toString().toStdString());
        if (b.value(QStringLiteral("triggerType")).toString() == QStringLiteral("CC") && action &&
            *action >= Action::Scene1 && *action <= Action::Scene32) {
            const int scene = static_cast<int>(*action) - static_cast<int>(Action::Scene1) + 1;
            b.insert(QStringLiteral("value"), 39 + scene);
            interimBindings[i] = b;
        }
    }
    interim.insert(QStringLiteral("bindings"), interimBindings);
    AppSettings fixed;
    applySettingsJson(interim, fixed);
    const auto hasFixedBinding = [&fixed](const std::string& action, int value) {
        return std::any_of(fixed.bindings.begin(), fixed.bindings.end(), [&](const MidiBinding& b) {
            return b.action == action && b.triggerType == "CC" && b.value == value;
        });
    };
    check(hasFixedBinding("Scena 32", sceneCc(32)), "migrazione CC scena 32");
    check(!hasFixedBinding("Scena 25", 64), "CC 64 non aggregato a una scena");
}

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    if (!dir.isValid()) {
        std::cerr << "Impossibile creare directory temporanea" << std::endl;
        return 2;
    }
    testTypes();
    testJsonRoundTrip();
    testSceneMigration();
    testZip(dir);
    testPack(dir);
    if (failures == 0) std::cout << "Tutti i test del core sono passati." << std::endl;
    return failures == 0 ? 0 : 1;
}
