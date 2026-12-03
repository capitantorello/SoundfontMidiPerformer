#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QString>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#include "core/ChordTranspose.h"
#include "core/KaraokeTimeline.h"
#include "core/Library.h"
#include "core/MidiFile.h"
#include "core/MidiImport.h"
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
    check(actionName(Action::Scene16) == "Scena 16", "nome azione Scena 16");
    check(actionFromName("Scena 16") == Action::Scene16, "azione da nome Scena 16");
    check(!actionFromName("Scena 17").has_value(), "azione Scena 17 rimossa");
    check(actionFromName("Pagina successiva") == Action::PageNext, "azione da nome");
    check(!actionFromName("inesistente").has_value(), "azione sconosciuta");
    check(actionName(Action::HoldTrack1) == "Hold traccia 1", "nome azione Hold 1");
    check(actionName(Action::HoldTrack16) == "Hold traccia 16", "nome azione Hold 16");
    check(actionFromName("Hold traccia 8") == Action::HoldTrack8, "azione Hold da nome");
    check(holdTrackFromAction(Action::HoldTrack1) == 1 &&
              holdTrackFromAction(Action::HoldTrack16) == 16 &&
              holdTrackFromAction(Action::Panic) == 0,
          "conversione azione Hold → traccia");
    check(allActionNames().size() > 40, "elenco azioni con Hold");
    check(actionFromName("Riproduci / Pausa MIDI") == Action::PlaybackPlayPause &&
              actionFromName("Azzera trasposizione riproduzione") ==
                  Action::PlaybackTransposeReset,
          "azioni lettore karaoke");
    check(kScenes == 16, "numero scene");
    check(sceneCc(1) == 20 && sceneCc(12) == 31 && sceneCc(13) == 33 && sceneCc(16) == 36,
          "CC selezione scena");
    check(sceneKeyCode(1) == 0x70 && sceneKeyCode(12) == 0x7B &&
              sceneKeyCode(13) == 0x170 && sceneKeyCode(16) == 0x173,
          "codici tasto scene");
    check(clampInt(200, 0, 127) == 127 && clampInt(-5, 0, 127) == 0, "clampInt");
    check(defaultSettings().audio.maxPolyphony == 128, "polifonia predefinita");
    check(!defaultSettings().registrations[0].scenes[0].tracks[0].hold,
          "hold disattivato di default");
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
    original.registrations[0].currentPage = 7;
    Registration second = original.registrations[0];
    second.id = makeUuid();
    second.name = "Secondo brano";
    second.currentPage = 3;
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
    original.registrations[0].scenes[3].tracks[7].hold = true;
    original.registrations[0].scenes[15].name = "Scena finale";
    original.registrations[0].scenes[15].tracks[0].program = 42;
    original.activeScene = 16;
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
    check(restored.registrations[0].currentPage == 7 && restored.registrations[1].currentPage == 3,
          "pagina memorizzata per brano dopo JSON");
    check(restored.playlists[0].items == original.playlists[0].items, "ordine playlist dopo JSON");
    check(restored.playlists[0].currentIndex == 1, "posizione playlist dopo JSON");
    const auto& t = restored.registrations[0].scenes[3].tracks[7];
    check(t.splitLeft == 48 && t.splitRight == 72 && t.pan == -20, "split/pan dopo JSON");
    check(t.transpose == 7, "traspose traccia dopo JSON");
    check(!t.receiveSustain && !t.receivePitchBend && !t.receiveModulation,
          "filtri controlli dopo JSON");
    check(t.hold, "hold dopo JSON");
    check(restored.registrations[0].scenes[15].name == "Scena finale" &&
              restored.registrations[0].scenes[15].tracks[0].program == 42,
          "scena 16 dopo JSON");
    check(restored.activeScene == 16, "scena attiva 16 dopo JSON");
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
    check(!legacyTrack.hold, "hold assente resta disattivato");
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
    r.scenes[0].tracks[0].hold = true;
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
    check(imported.registrations[1].scenes[0].tracks[0].hold,
          "hold preservato nel pack");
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
    QJsonObject obsolete;
    obsolete.insert(QStringLiteral("id"), 1234);
    obsolete.insert(QStringLiteral("action"), QStringLiteral("Scena 17"));
    obsolete.insert(QStringLiteral("triggerType"), QStringLiteral("CC"));
    obsolete.insert(QStringLiteral("value"), 53);
    QJsonArray legacyBindings;
    legacyBindings.append(obsolete);
    root.insert(QStringLiteral("bindings"), legacyBindings);

    AppSettings restored;
    applySettingsJson(root, restored);
    check(restored.activeScene == kScenes, "clamp scena attiva dopo migrazione");
    check(restored.registrations[0].scenes[9].index == 10, "scene vecchie conservate");
    check(restored.registrations[0].scenes[15].index == 16, "nuove scene aggiunte");
    check(restored.registrations[0].scenes[15].tracks[0].program == 1,
          "nuove scene inizializzate ai default");
    const auto hasBinding = [&restored](const std::string& action, const std::string& type, int value) {
        return std::any_of(restored.bindings.begin(), restored.bindings.end(),
                           [&](const MidiBinding& b) {
                               return b.action == action && b.triggerType == type && b.value == value;
                           });
    };
    check(hasBinding("Scena 16", "KEY", sceneKeyCode(16)), "binding tasto scena 16 migrato");
    check(hasBinding("Scena 16", "CC", sceneCc(16)), "binding CC scena 16 migrato");
    check(hasBinding("Scena 1", "CC", sceneCc(1)), "binding CC scena 1 migrato");
    check(std::none_of(restored.bindings.begin(), restored.bindings.end(),
                       [](const MidiBinding& b) { return b.action == "Scena 17"; }),
          "binding scena obsoleta rimosso");

    // Uno dei profili di test aveva la mappa CC 40..55: va riscritta senza
    // lasciare il pedale sustain (CC 64) agganciato a una scena.
    QJsonObject interim = settingsToJson(restored);
    QJsonArray interimBindings = interim.value(QStringLiteral("bindings")).toArray();
    for (int i = 0; i < interimBindings.size(); ++i) {
        QJsonObject b = interimBindings.at(i).toObject();
        const auto action = actionFromName(b.value(QStringLiteral("action")).toString().toStdString());
        if (b.value(QStringLiteral("triggerType")).toString() == QStringLiteral("CC") && action &&
            *action >= Action::Scene1 && *action <= Action::Scene16) {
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
    check(hasFixedBinding("Scena 16", sceneCc(16)), "migrazione CC scena 16");
    check(!hasFixedBinding("Scena 16", 55), "mappa CC obsoleta riscritta");
    check(std::none_of(fixed.bindings.begin(), fixed.bindings.end(), [](const MidiBinding& b) {
              return b.action.rfind("Scena ", 0) == 0 && b.triggerType == "CC" && b.value == 64;
          }),
          "CC 64 non aggregato a una scena");
}

void testPagePerRegistration() {
    AppSettings settings = defaultSettings();
    settings.registrations[0].currentPage = 9;

    const QJsonObject json = settingsToJson(settings);
    const QJsonObject firstReg = json.value(QStringLiteral("registrations")).toArray().at(0).toObject();
    check(firstReg.value(QStringLiteral("page")).toInt() == 9, "pagina scritta nel brano");
    bool sceneHasPage = false;
    for (const QJsonValue& value : firstReg.value(QStringLiteral("scenes")).toArray())
        sceneHasPage = sceneHasPage || value.toObject().contains(QStringLiteral("page"));
    check(!sceneHasPage, "pagina non serializzata dentro le scene");

    AppSettings restored;
    applySettingsJson(json, restored);
    check(restored.registrations[0].currentPage == 9, "pagina per brano dopo JSON");

    // I file storici memorizzavano la pagina in ogni scena: resta quella attiva.
    QJsonObject legacy = settingsToJson(settings);
    QJsonArray legacyRegs = legacy.value(QStringLiteral("registrations")).toArray();
    QJsonObject legacyReg = legacyRegs.at(0).toObject();
    legacyReg.remove(QStringLiteral("page"));
    QJsonArray legacyScenes = legacyReg.value(QStringLiteral("scenes")).toArray();
    for (int i = 0; i < legacyScenes.size(); ++i) {
        QJsonObject sceneObject = legacyScenes.at(i).toObject();
        sceneObject.insert(QStringLiteral("page"), i + 4);
        legacyScenes[i] = sceneObject;
    }
    legacyReg.insert(QStringLiteral("scenes"), legacyScenes);
    legacyRegs[0] = legacyReg;
    legacy.insert(QStringLiteral("registrations"), legacyRegs);
    legacy.insert(QStringLiteral("activeScene"), 3);

    AppSettings migrated;
    applySettingsJson(legacy, migrated);
    check(migrated.registrations[0].currentPage == 6,
          "pagina legacy migrata dalla scena attiva");
}

using Bytes = std::vector<std::uint8_t>;

void pushU16(Bytes& bytes, std::uint16_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value >> 8));
    bytes.push_back(static_cast<std::uint8_t>(value & 0xFF));
}

void pushU32(Bytes& bytes, std::uint32_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value >> 24));
    bytes.push_back(static_cast<std::uint8_t>(value >> 16));
    bytes.push_back(static_cast<std::uint8_t>(value >> 8));
    bytes.push_back(static_cast<std::uint8_t>(value & 0xFF));
}

void pushVarLen(Bytes& bytes, long long value) {
    std::uint32_t v = static_cast<std::uint32_t>(value);
    Bytes encoded{static_cast<std::uint8_t>(v & 0x7F)};
    v >>= 7;
    while (v > 0) {
        encoded.insert(encoded.begin(), static_cast<std::uint8_t>((v & 0x7F) | 0x80));
        v >>= 7;
    }
    bytes.insert(bytes.end(), encoded.begin(), encoded.end());
}

void pushEvent(Bytes& bytes, long long delta, const Bytes& payload) {
    pushVarLen(bytes, delta);
    bytes.insert(bytes.end(), payload.begin(), payload.end());
}

void pushMeta(Bytes& bytes, long long delta, std::uint8_t type, const std::string& text) {
    Bytes payload{0xFF, type};
    pushVarLen(payload, static_cast<long long>(text.size()));
    payload.insert(payload.end(), text.begin(), text.end());
    pushEvent(bytes, delta, payload);
}

void pushTrack(Bytes& midi, const Bytes& track) {
    midi.insert(midi.end(), {'M', 'T', 'r', 'k'});
    pushU32(midi, static_cast<std::uint32_t>(track.size()));
    midi.insert(midi.end(), track.begin(), track.end());
}

std::string makeTestMidi(const QString& path, bool withMarkers = true, bool karaoke = false,
                         bool karaokeText = false, bool slashChord = false,
                         bool alignedChords = false,
                         const std::string& longText = std::string(),
                         bool joinedSyllables = false, bool singleLetterLyrics = false,
                         bool copyrightText = false, bool spacedSyllables = false,
                         bool lineBreaks = false, bool timingMeta = false) {
    Bytes track0;
    long long tick = 0;
    const auto meta = [&](std::uint8_t type, const std::string& text, long long atTick) {
        pushMeta(track0, atTick - tick, type, text);
        tick = atTick;
    };
    meta(0x03, "Titolo di prova", 0);
    if (timingMeta) {
        meta(0x51, std::string("\x07\xA1\x20", 3), 0);
        meta(0x58, std::string("\x03\x02\x18\x08", 4), 0);
    }
    if (withMarkers) {
        meta(0x01, "Cmaj7", 0);
        meta(0x06, "Intro", 0);
    }
    if (karaoke) {
        meta(0x05, "La/", 0);
        meta(0x05, "la/", 960);
        meta(0x05, "la", 1920);
    }
    if (karaokeText) {
        meta(0x01, "La/", 960);
        meta(0x01, "la/", 1920);
        meta(0x01, "la", 2880);
    }
    if (alignedChords) {
        meta(0x05, "La/", 0);
        meta(0x05, "la/", 960);
        meta(0x05, "la/", 1920);
        meta(0x01, "G", 1920);
        meta(0x05, "la", 2880);
    }
    if (slashChord) meta(0x01, "C / G", 1920);
    if (!longText.empty()) meta(0x01, longText, 960);
    if (copyrightText) {
        meta(0x01, "All rights reserved", 0);
        meta(0x01, "(C)1996 Edirol Italy", 0);
    }
    if (spacedSyllables) {
        meta(0x01, "Allrightsreserved", 0);  // copyright senza spazi, come nei .kar
        meta(0x05, "Mi ", 0);
        meta(0x05, "al", 480);
        meta(0x05, "zo ", 960);
        meta(0x05, "e ", 1440);
        meta(0x05, "fuori ", 1920);
    }
    if (lineBreaks) {
        meta(0x05, "All rights reserved\n", 0);  // copyright dentro le lyric
        meta(0x05, "Mi ", 0);
        meta(0x05, "alzo\n", 480);
        meta(0x05, "e ", 960);
        meta(0x05, "fuori\n", 1440);
    }
    if (joinedSyllables) {
        meta(0x05, "Mi/", 0);
        meta(0x05, "al", 480);
        meta(0x05, "zo/", 960);
        meta(0x05, "e", 1440);
    }
    if (singleLetterLyrics) {
        meta(0x05, "A/", 0);
        meta(0x05, "E/", 480);
        meta(0x01, "Am", 960);
    }
    if (withMarkers) {
        meta(0x06, "Strofa 1", 3840);
        meta(0x06, "Ritornello", 7680);
        pushEvent(track0, 9600 - tick, {0xFF, 0x2F, 0x00});
    } else {
        pushEvent(track0, std::max<long long>(1, 1920 - tick), {0xFF, 0x2F, 0x00});
    }

    Bytes track1;
    pushEvent(track1, 0, {0xC0, 0x00});       // programma GM 1
    pushEvent(track1, 0, {0xB0, 0x07, 100});  // volume
    pushEvent(track1, 0, {0x90, 60, 100});
    pushEvent(track1, 0, {64, 100});          // running status
    pushEvent(track1, 0, {67, 100});
    pushEvent(track1, 1920, {0x80, 60, 0});
    pushEvent(track1, 0, {0x90, 64, 0});      // Note On vel=0 diventa Note Off
    pushEvent(track1, 0, {67, 0});            // ancora running status
    pushEvent(track1, 1920, {0xC0, 0x04});    // programma GM 5
    pushEvent(track1, 0, {0x90, 57, 100});
    pushEvent(track1, 0, {60, 100});
    pushEvent(track1, 0, {64, 100});
    pushEvent(track1, 1920, {0x80, 57, 0});
    pushEvent(track1, 0, {0x80, 60, 0});
    pushEvent(track1, 0, {0x80, 64, 0});
    pushEvent(track1, 1920, {0xC0, 0x09});    // programma GM 10
    pushEvent(track1, 0, {0x90, 60, 110});
    pushEvent(track1, 0, {64, 110});
    pushEvent(track1, 0, {67, 110});
    pushEvent(track1, 1920, {0x80, 60, 0});
    pushEvent(track1, 0, {0x80, 64, 0});
    pushEvent(track1, 0, {0x80, 67, 0});
    pushEvent(track1, 0, {0xFF, 0x2F, 0x00});

    Bytes midi{'M', 'T', 'h', 'd'};
    pushU32(midi, 6);
    pushU16(midi, 1);
    pushU16(midi, 2);
    pushU16(midi, 480);
    pushTrack(midi, track0);
    pushTrack(midi, track1);

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) return "impossibile scrivere MIDI di test";
    const QByteArray bytes(reinterpret_cast<const char*>(midi.data()),
                           static_cast<int>(midi.size()));
    if (file.write(bytes) != bytes.size()) return "scrittura MIDI incompleta";
    return std::string();
}

void checkEssentialScore(const std::string& score, const std::string& context) {
    static const std::vector<std::string> forbidden = {
        "=== Scena", "Titolo:", "Titolo di prova", "Analisi automatica", "Testi karaoke rilevati",
        "Testo:", "Accordi:", "Voce (karaoke):", "Voce:", "Traccia:",
        "Programmi GM:", "Note:"};
    check(!score.empty(), context + ": spartito generato non vuoto");
    check(score.back() == '\n', context + ": righe terminate a capo");
    check(score.find("\n\n") == std::string::npos, context + ": nessuna riga vuota");
    for (const std::string& token : forbidden)
        check(score.find(token) == std::string::npos, context + ": assente " + token);
}

void testMidiImport(QTemporaryDir& dir) {
    const QString path = QDir(dir.path()).filePath("brano.mid");
    const std::string writeError = makeTestMidi(path);
    check(writeError.empty(), "creazione MIDI di test: " + writeError);

    ParsedMidi parsed;
    std::string error;
    check(parseMidiFile(path.toStdString(), &parsed, &error), "parser SMF: " + error);
    check(parsed.notes.size() == 9, "note parse dal MIDI");
    check(parsed.title == "Titolo di prova", "titolo dal MIDI");
    check(parsed.lastTick == 9600, "tick finale del MIDI");
    check(!parsed.karaoke, "MIDI senza testi karaoke");

    const QString timingPath = QDir(dir.path()).filePath("brano_con_tempo.mid");
    const std::string timingWriteError =
        makeTestMidi(timingPath, true, false, false, false, false, std::string(), false,
                     false, false, false, false, true);
    check(timingWriteError.empty(), "creazione MIDI con tempo: " + timingWriteError);
    ParsedMidi timing;
    check(parseMidiFile(timingPath.toStdString(), &timing, &error),
          "parser MIDI con tempo/metro: " + error);
    check(timing.tempos.size() == 1 && timing.tempos[0].microsPerQuarter == 500000,
          "tempo letto da meta 0x51");
    check(timing.timeSignatures.size() == 1 && timing.timeSignatures[0].numerator == 3 &&
              timing.timeSignatures[0].denominator == 4,
          "metro letto da meta 0x58");

    MidiImportResult result;
    check(importMidiFile(path.toStdString(), 3, &result, &error), "import MIDI: " + error);
    check(result.sceneCount == 3 && result.sections.size() == 3, "sezioni rilevate da marker");
    check(result.sections[0].name == "Intro", "nome sezione Intro");
    check(!result.sections[0].chords.empty() && result.sections[0].chords[0] == "Cmaj7",
          "accordo letto dal testo MIDI");
    check(result.scenes[0].tracks[0].enabled && result.scenes[0].tracks[0].program == 1,
          "programma GM della prima scena");
    check(result.scenes[1].tracks[0].program == 5, "programma GM della seconda scena");
    checkEssentialScore(result.scoreText, "MIDI di base");
    check(result.scoreText.find("Cmaj7\n") == 0, "accordo in cima allo spartito generato");
    check(result.scoreText.find("Ritornello") == std::string::npos,
          "nessuna intestazione di sezione nello spartito");
    check(result.scenes[15].name.find("non usata") != std::string::npos,
          "scene oltre il limite disabilitate");

    MidiImportResult merged;
    check(importMidiFile(path.toStdString(), 2, &merged, &error), "import MIDI con fusione: " + error);
    check(merged.sections.size() == 2 && merged.sceneCount == 2, "fusione fino al limite");
    check(merged.sections[1].name.find("/") != std::string::npos,
          "nomi conservati durante la fusione");

    const QString heuristicPath = QDir(dir.path()).filePath("brano_senza_marker.mid");
    const std::string heuristicWriteError = makeTestMidi(heuristicPath, false);
    check(heuristicWriteError.empty(), "creazione MIDI senza marker: " + heuristicWriteError);
    MidiImportResult heuristic;
    check(importMidiFile(heuristicPath.toStdString(), 3, &heuristic, &error),
          "import MIDI senza marker: " + error);
    check(heuristic.sections.size() == 3 && heuristic.sceneCount == 3,
          "sezioni dedotte dalle euristiche");
    check(heuristic.sections[0].name.find("Sezione") != std::string::npos,
          "etichetta sezione generata senza marker");
    check(!heuristic.sections[0].chords.empty() && heuristic.sections[0].chords[0] == "C",
          "accordo calcolato dalle note del MIDI");

    const QString midKaraokePath = QDir(dir.path()).filePath("brano_con_karaoke.mid");
    const std::string midKaraokeWriteError = makeTestMidi(midKaraokePath, true, true);
    check(midKaraokeWriteError.empty(), "creazione MIDI con karaoke: " + midKaraokeWriteError);
    ParsedMidi midKaraokeParsed;
    check(parseMidiFile(midKaraokePath.toStdString(), &midKaraokeParsed, &error),
          "parser MIDI con karaoke: " + error);
    check(midKaraokeParsed.karaoke, "karaoke rilevato dal contenuto del .mid");
    MidiImportResult midKaraoke;
    check(importMidiFile(midKaraokePath.toStdString(), 3, &midKaraoke, &error),
          "import MIDI con karaoke: " + error);
    checkEssentialScore(midKaraoke.scoreText, "MIDI con karaoke");
    check(midKaraoke.scoreText.find("Cmaj7\nLa la la\n") != std::string::npos,
          "accordo sopra la frase karaoke del .mid");

    const QString midTextPath = QDir(dir.path()).filePath("brano_con_testo_karaoke.mid");
    const std::string midTextWriteError = makeTestMidi(midTextPath, true, false, true);
    check(midTextWriteError.empty(), "creazione MIDI con testo karaoke: " + midTextWriteError);
    ParsedMidi midTextParsed;
    check(parseMidiFile(midTextPath.toStdString(), &midTextParsed, &error),
          "parser MIDI con testo karaoke: " + error);
    check(midTextParsed.karaoke, "karaoke di tipo 1 rilevato dal .mid");
    MidiImportResult midText;
    check(importMidiFile(midTextPath.toStdString(), 3, &midText, &error),
          "import MIDI con testo karaoke: " + error);
    checkEssentialScore(midText.scoreText, "MIDI con testo karaoke");
    check(midText.scoreText.find("Cmaj7\nLa la la\n") != std::string::npos,
          "accordo sopra la frase di tipo 1 da .mid");

    const QString alignedPath = QDir(dir.path()).filePath("brano_con_accordi_allineati.mid");
    const std::string alignedWriteError =
        makeTestMidi(alignedPath, true, false, false, false, true);
    check(alignedWriteError.empty(), "creazione MIDI con accordi allineati: " + alignedWriteError);
    MidiImportResult aligned;
    check(importMidiFile(alignedPath.toStdString(), 3, &aligned, &error),
          "import MIDI con accordi allineati: " + error);
    checkEssentialScore(aligned.scoreText, "MIDI con accordi allineati");
    check(aligned.scoreText.find("Cmaj7 G\nLa la la la\n") != std::string::npos,
          "accordi allineati alle parole del testo");

    // Le lyric karaoke sono sillabe: '/' chiude la parola, le altre sillabe
    // vanno attaccate. Le note legali non fanno parte del testo.
    const QString syllablesPath = QDir(dir.path()).filePath("brano_con_sillabe.mid");
    const std::string syllablesWriteError = makeTestMidi(
        syllablesPath, true, false, false, false, false, std::string(), true, false, true);
    check(syllablesWriteError.empty(), "creazione MIDI con sillabe: " + syllablesWriteError);
    MidiImportResult syllables;
    check(importMidiFile(syllablesPath.toStdString(), 3, &syllables, &error),
          "import MIDI con sillabe: " + error);
    checkEssentialScore(syllables.scoreText, "MIDI con sillabe karaoke");
    check(syllables.scoreText.find("Mi alzo e") != std::string::npos,
          "sillabe karaoke unite in parole");
    check(syllables.scoreText.find("Mi al zo") == std::string::npos,
          "nessuno spazio tra le sillabe della stessa parola");
    check(syllables.scoreText.find("rights reserved") == std::string::npos &&
              syllables.scoreText.find("Edirol") == std::string::npos,
          "testo legale escluso dallo spartito");

    // Nei .kar reali le parole non usano '/': gli spazi sono dentro i meta
    // event e il testo legale arriva senza spazi.
    const QString spacedPath = QDir(dir.path()).filePath("brano_con_sillabe_spaziate.mid");
    const std::string spacedWriteError = makeTestMidi(
        spacedPath, true, false, false, false, false, std::string(), false, false, false, true);
    check(spacedWriteError.empty(), "creazione MIDI con sillabe spaziate: " + spacedWriteError);
    MidiImportResult spaced;
    check(importMidiFile(spacedPath.toStdString(), 3, &spaced, &error),
          "import MIDI con sillabe spaziate: " + error);
    checkEssentialScore(spaced.scoreText, "MIDI con sillabe spaziate");
    check(spaced.scoreText.find("Mi alzo e fuori") != std::string::npos,
          "spazi originali delle sillabe preservati");
    check(spaced.scoreText.find("Allrightsreserved") == std::string::npos,
          "copyright compatto escluso dallo spartito");

    // I ritorni a capo presenti nei meta event vanno rispettati, e il
    // copyright può trovarsi dentro le lyric stesse.
    const QString breaksPath = QDir(dir.path()).filePath("brano_con_a_capo.mid");
    const std::string breaksWriteError = makeTestMidi(
        breaksPath, true, false, false, false, false, std::string(), false, false, false,
        false, true);
    check(breaksWriteError.empty(), "creazione MIDI con a capo: " + breaksWriteError);
    MidiImportResult breaks;
    check(importMidiFile(breaksPath.toStdString(), 3, &breaks, &error),
          "import MIDI con a capo: " + error);
    checkEssentialScore(breaks.scoreText, "MIDI con a capo");
    check(breaks.scoreText.find("Mi alzo\n") != std::string::npos &&
              breaks.scoreText.find("e fuori\n") != std::string::npos,
          "a capo originali preservati nello spartito");
    check(breaks.scoreText.find("rights reserved") == std::string::npos,
          "copyright nelle lyric escluso dallo spartito");

    // Le sillabe di una lettera non devono diventare accordi.
    const QString lettersPath = QDir(dir.path()).filePath("brano_con_sillabe_a_e.mid");
    const std::string lettersWriteError = makeTestMidi(
        lettersPath, true, false, false, false, false, std::string(), false, true);
    check(lettersWriteError.empty(), "creazione MIDI con sillabe A/E: " + lettersWriteError);
    MidiImportResult letters;
    check(importMidiFile(lettersPath.toStdString(), 3, &letters, &error),
          "import MIDI con sillabe A/E: " + error);
    check(letters.scoreText.find("A E\n") != std::string::npos,
          "sillabe A/E restano nel testo");
    const auto& letterChords = letters.sections[0].chords;
    check(std::find(letterChords.begin(), letterChords.end(), "Am") != letterChords.end() &&
              std::find(letterChords.begin(), letterChords.end(), "A") == letterChords.end() &&
              std::find(letterChords.begin(), letterChords.end(), "E") == letterChords.end(),
          "sillabe A/E non lette come accordi");

    // Una frase lunga più di 100 caratteri deve arrivare intera nel TXT: il
    // taglio eventuale è solo un a capo visivo, non una perdita di testo.
    std::string longLine;
    for (int i = 0; i < 50; ++i) longLine += "la ";
    longLine.pop_back();
    const QString longPath = QDir(dir.path()).filePath("brano_con_testo_lungo.mid");
    const std::string longWriteError =
        makeTestMidi(longPath, true, false, false, false, false, longLine);
    check(longWriteError.empty(), "creazione MIDI con testo lungo: " + longWriteError);
    MidiImportResult longScore;
    check(importMidiFile(longPath.toStdString(), 3, &longScore, &error),
          "import MIDI con testo lungo: " + error);
    checkEssentialScore(longScore.scoreText, "MIDI con testo lungo");
    check(longScore.scoreText.find(longLine) != std::string::npos,
          "testo lungo estratto senza troncamento");
    check(longLine.size() > 100 && longScore.scoreText.find("...") == std::string::npos,
          "nessun taglio con ellissi nel testo generato");

    const QString slashPath = QDir(dir.path()).filePath("accordo_con_slash.mid");
    const std::string slashWriteError = makeTestMidi(slashPath, false, false, false, true);
    check(slashWriteError.empty(), "creazione MIDI con accordo slash: " + slashWriteError);
    ParsedMidi slashParsed;
    check(parseMidiFile(slashPath.toStdString(), &slashParsed, &error),
          "parser MIDI con accordo slash: " + error);
    check(!slashParsed.karaoke, "accordo con slash non scambiato per karaoke");
    MidiImportResult slash;
    check(importMidiFile(slashPath.toStdString(), 1, &slash, &error),
          "import MIDI con accordo slash: " + error);
    checkEssentialScore(slash.scoreText, "MIDI con accordo slash");
    check(slash.scoreText.find("C / G\n") != std::string::npos,
          "accordo slash conservato sulla propria riga");

    const QString karPath = QDir(dir.path()).filePath("brano.kar");
    const std::string karWriteError = makeTestMidi(karPath, true, true);
    check(karWriteError.empty(), "creazione file .kar di test: " + karWriteError);
    ParsedMidi karParsed;
    check(parseMidiFile(karPath.toStdString(), &karParsed, &error), "parser .kar: " + error);
    check(karParsed.karaoke, "file .kar riconosciuto");
    MidiImportResult kar;
    check(importMidiFile(karPath.toStdString(), 3, &kar, &error), "import .kar: " + error);
    checkEssentialScore(kar.scoreText, "Karaoke .kar");
    check(kar.scoreText.find("Cmaj7\nLa la la\n") != std::string::npos,
          "accordo sopra la frase karaoke del .kar");
    check(kar.sections[0].chords.size() == 1 && kar.sections[0].chords[0] == "Cmaj7",
          "accordo letto anche dal .kar");
    Registration karReg;
    check(createRegistrationFromMidi(karPath.toStdString(), 3, &karReg, &error),
          "creazione registrazione da .kar: " + error);
    check(karReg.score.has_value() && karReg.score->kind == "TXT",
          "spartito TXT generato dal .kar");

    Registration reg;
    check(createRegistrationFromMidi(path.toStdString(), 3, &reg, &error),
          "creazione registrazione da MIDI: " + error);
    check(reg.score.has_value() && reg.score->kind == "TXT", "spartito TXT generato");
    check(reg.currentPage == 1, "pagina iniziale del brano generato");
    check(reg.score->linesPerPage == 32 && reg.score->charsPerLine == 100,
          "metriche pagina spartito generato");
    check(reg.score->sha256.size() == 64, "checksum spartito generato");
    check(QFile::exists(QString::fromStdString(reg.score->path)), "file spartito generato su disco");
    check(reg.name == "Titolo di prova", "nome brano dal titolo MIDI");
}

void testChordTranspose() {
    check(isChordLine("Cmaj7 G"), "riga accordi riconosciuta");
    check(!isChordLine("La la la"), "testo non accordo");
    check(transposeChordLine("Cmaj7 G", 2) == "Dmaj7 A", "trasposizione accordi");
    check(transposeChordLine("C / G", 2) == "D / A", "trasposizione slash");
    check(transposeChordLine("Bbm7", -1) == "Am7", "trasposizione bemolle");
}

void testKaraokeTimeline() {
    ParsedMidi midi;
    midi.ticksPerQuarter = 480;
    midi.lastTick = 1920;
    midi.tempos.push_back({0, 500000});
    midi.timeSignatures.push_back({0, 4, 4});
    midi.notes.push_back({0, 960, 0, 60, 100});
    midi.notes.push_back({960, 1920, 0, 67, 100});
    midi.texts.push_back({0, 5, "Mi "});
    midi.texts.push_back({480, 5, "alzo "});

    KaraokeTimeline timeline;
    check(timeline.load(midi), "timeline caricata");
    check(timeline.tempoBpmAt(0) == 120, "120 BPM");
    const long long halfSecond = timeline.advanceTicks(0, 0.5, 1.0);
    check(halfSecond == 480, "tick dopo mezzo secondo");
    const long long oneSecond = timeline.advanceTicks(0, 1.0, 1.0);
    check(oneSecond == 960, "tick dopo un secondo");
    int bar = 0;
    int beat = 0;
    timeline.barBeatAt(1920, &bar, &beat);
    check(bar == 2 && beat == 1, "tick 1920 = battuta 2 battito 1");
    check(timeline.tickForBarBeat(2, 1) == 1920, "battuta 2 → tick 1920");
    check(timeline.lines().size() >= 1 && timeline.lines()[0].syllables.size() == 2,
          "sillabe raggruppate in righe");
    check(!timeline.lines().empty() &&
              timeline.lines()[0].syllables[0].text == "Mi ",
          "spazio di fine parola conservato");
    check(timeline.events().size() == 4, "eventi note ordinati");
}

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    if (!dir.isValid()) {
        std::cerr << "Impossibile creare directory temporanea" << std::endl;
        return 2;
    }
    // Il percorso dati dell'app è condiviso: i test lo confinano nella dir temporanea.
    qputenv("APPDATA", dir.path().toUtf8());
    testTypes();
    testJsonRoundTrip();
    testSceneMigration();
    testPagePerRegistration();
    testZip(dir);
    testPack(dir);
    testMidiImport(dir);
    testChordTranspose();
    testKaraokeTimeline();
    if (failures == 0) std::cout << "Tutti i test del core sono passati." << std::endl;
    return failures == 0 ? 0 : 1;
}
