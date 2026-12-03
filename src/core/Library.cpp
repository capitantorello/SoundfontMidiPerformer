#include "Library.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QSaveFile>
#include <QStandardPaths>
#include <QString>
#include <QDateTime>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <utility>

namespace sint {
namespace {

QString appDataRoot() {
    const QByteArray env = qgetenv("APPDATA");
    if (!env.isEmpty()) return QString::fromLocal8Bit(env.constData());
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

int jsonInt(const QJsonObject& o, const QString& key, int fallback) {
    const QJsonValue v = o.value(key);
    return v.isDouble() ? v.toInt() : fallback;
}

bool jsonBool(const QJsonObject& o, const QString& key, bool fallback) {
    const QJsonValue v = o.value(key);
    return v.isBool() ? v.toBool() : fallback;
}

QString jsonString(const QJsonObject& o, const QString& key, const QString& fallback = {}) {
    const QJsonValue v = o.value(key);
    return v.isString() ? v.toString() : fallback;
}

MidiBinding binding(int id, const std::string& action, const std::string& type, int value,
                    int channel = 0, const std::string& rule = "ANY", int minValue = 0,
                    bool consume = true) {
    MidiBinding b;
    b.id = id;
    b.action = action;
    b.triggerType = type;
    b.channel = channel;
    b.value = value;
    b.minValue = minValue;
    b.valueRule = rule;
    b.consume = consume;
    return b;
}

bool obsoleteSceneBinding(const MidiBinding& b) {
    const std::string prefix = "Scena ";
    if (b.action.compare(0, prefix.size(), prefix) != 0) return false;
    const std::string suffix = b.action.substr(prefix.size());
    if (suffix.empty()) return false;
    for (unsigned char c : suffix) {
        if (!std::isdigit(c)) return false;
    }
    return std::atoi(suffix.c_str()) > kScenes;
}

// Le configurazioni con 10 scene non avevano i binding per le scene 11..16 né
// la selezione diretta via CC: li aggiunge senza sovrascrivere quelli già rimappati.
// I binding delle scene 17..32 delle versioni precedenti vengono rimossi.
void ensureSceneBindings(AppSettings& s) {
    s.bindings.erase(std::remove_if(s.bindings.begin(), s.bindings.end(), obsoleteSceneBinding),
                     s.bindings.end());
    // Migrazione dalla mappa CC 40..55 usata da una build interna: se tutte le
    // scene hanno ancora quella coppia, riscrive i CC evitando di rubare CC 64.
    bool oldCcMap = true;
    for (int scene = 1; scene <= kScenes && oldCcMap; ++scene) {
        const std::string action = actionName(static_cast<Action>(
            static_cast<int>(Action::Scene1) + scene - 1));
        oldCcMap = std::any_of(s.bindings.begin(), s.bindings.end(), [&](const MidiBinding& b) {
            return b.action == action && b.triggerType == "CC" && b.value == 39 + scene;
        });
    }
    if (oldCcMap) {
        for (auto& b : s.bindings) {
            const auto action = actionFromName(b.action);
            if (b.triggerType != "CC" || !action ||
                *action < Action::Scene1 || *action > Action::Scene16)
                continue;
            const int scene = static_cast<int>(*action) - static_cast<int>(Action::Scene1) + 1;
            b.value = sceneCc(scene);
        }
    }

    int nextId = 0;
    for (const auto& b : s.bindings) nextId = std::max(nextId, b.id);
    for (int scene = 1; scene <= kScenes; ++scene) {
        const std::string action = actionName(static_cast<Action>(
            static_cast<int>(Action::Scene1) + scene - 1));
        const auto hasType = [&](const std::string& type) {
            return std::any_of(s.bindings.begin(), s.bindings.end(), [&](const MidiBinding& b) {
                return b.action == action && b.triggerType == type;
            });
        };
        if (!hasType("KEY"))
            s.bindings.push_back(binding(++nextId, action, "KEY", sceneKeyCode(scene)));
        if (!hasType("CC"))
            s.bindings.push_back(binding(++nextId, action, "CC", sceneCc(scene)));
    }
}

QJsonObject trackJson(const TrackSettings& t) {
    QJsonObject o;
    o["enabled"] = t.enabled;
    o["receiveChannel"] = t.receiveChannel;
    o["bankMSB"] = t.bankMSB;
    o["bankLSB"] = t.bankLSB;
    o["program"] = t.program;
    o["volume"] = t.volume;
    o["expression"] = t.expression;
    o["pan"] = t.pan;
    o["reverbSend"] = t.reverbSend;
    o["chorusSend"] = t.chorusSend;
    o["splitLeft"] = t.splitLeft;
    o["splitRight"] = t.splitRight;
    o["transpose"] = t.transpose;
    o["receiveSustain"] = t.receiveSustain;
    o["receivePitchBend"] = t.receivePitchBend;
    o["receiveModulation"] = t.receiveModulation;
    o["hold"] = t.hold;
    return o;
}

TrackSettings trackFromJson(const QJsonObject& o) {
    TrackSettings t;
    t.enabled = jsonBool(o, "enabled", t.enabled);
    t.receiveChannel = jsonInt(o, "receiveChannel", t.receiveChannel);
    t.bankMSB = jsonInt(o, "bankMSB", t.bankMSB);
    t.bankLSB = jsonInt(o, "bankLSB", t.bankLSB);
    t.program = jsonInt(o, "program", t.program);
    t.volume = jsonInt(o, "volume", t.volume);
    t.expression = jsonInt(o, "expression", t.expression);
    t.pan = jsonInt(o, "pan", t.pan);
    t.reverbSend = jsonInt(o, "reverbSend", t.reverbSend);
    t.chorusSend = jsonInt(o, "chorusSend", t.chorusSend);
    t.splitLeft = jsonInt(o, "splitLeft", t.splitLeft);
    t.splitRight = jsonInt(o, "splitRight", t.splitRight);
    t.transpose = jsonInt(o, "transpose", t.transpose);
    // Configurazioni scritte prima di questi campi devono mantenere il
    // comportamento storico: tutti i controlli abilitati.
    t.receiveSustain = jsonBool(o, "receiveSustain", t.receiveSustain);
    t.receivePitchBend = jsonBool(o, "receivePitchBend", t.receivePitchBend);
    t.receiveModulation = jsonBool(o, "receiveModulation", t.receiveModulation);
    // Le configurazioni storiche non avevano l'hold: resta disattivato.
    t.hold = jsonBool(o, "hold", t.hold);
    return t;
}

QJsonObject sceneJson(const Scene& s) {
    QJsonObject o;
    o["index"] = s.index;
    o["name"] = QString::fromStdString(s.name);
    QJsonObject g;
    g["reverbOn"] = s.global.reverbOn;
    g["reverbType"] = s.global.reverbType;
    g["chorusOn"] = s.global.chorusOn;
    g["chorusDepth"] = s.global.chorusDepth;
    o["global"] = g;
    QJsonArray tracks;
    for (const auto& t : s.tracks) tracks.append(trackJson(t));
    o["tracks"] = tracks;
    return o;
}

Scene sceneFromJson(const QJsonObject& o, int index) {
    Scene s;
    s.index = index;
    s.name = jsonString(o, "name", QString::fromStdString(s.name)).toStdString();
    const QJsonObject g = o.value("global").toObject();
    s.global.reverbOn = jsonBool(g, "reverbOn", s.global.reverbOn);
    s.global.reverbType = jsonInt(g, "reverbType", s.global.reverbType);
    s.global.chorusOn = jsonBool(g, "chorusOn", s.global.chorusOn);
    s.global.chorusDepth = jsonInt(g, "chorusDepth", s.global.chorusDepth);
    const QJsonArray arr = o.value("tracks").toArray();
    for (int i = 0; i < kTracks && i < arr.size(); ++i)
        s.tracks[i] = trackFromJson(arr.at(i).toObject());
    return s;
}

QJsonObject scoreJson(const ScoreRef& s) {
    QJsonObject o;
    o["path"] = QString::fromStdString(s.path);
    o["embeddedPath"] = QString::fromStdString(s.embeddedPath);
    o["scoreId"] = QString::fromStdString(s.scoreId);
    o["kind"] = QString::fromStdString(s.kind);
    o["linesPerPage"] = s.linesPerPage;
    o["charsPerLine"] = s.charsPerLine;
    o["sha256"] = QString::fromStdString(s.sha256);
    return o;
}

ScoreRef scoreFromJson(const QJsonObject& o) {
    ScoreRef s;
    s.path = jsonString(o, "path").toStdString();
    s.embeddedPath = jsonString(o, "embeddedPath").toStdString();
    s.scoreId = jsonString(o, "scoreId", QString::fromStdString(s.scoreId)).toStdString();
    s.kind = jsonString(o, "kind", QString::fromStdString(s.kind)).toStdString();
    s.linesPerPage = jsonInt(o, "linesPerPage", s.linesPerPage);
    s.charsPerLine = jsonInt(o, "charsPerLine", s.charsPerLine);
    s.sha256 = jsonString(o, "sha256").toStdString();
    return s;
}

QJsonObject registrationJson(const Registration& r) {
    QJsonObject o;
    o["id"] = QString::fromStdString(r.id);
    o["name"] = QString::fromStdString(r.name);
    o["order"] = r.order;
    o["rememberLastSceneAndPage"] = r.rememberLastSceneAndPage;
    if (r.score) o["score"] = scoreJson(*r.score);
    o["page"] = r.currentPage;
    QJsonArray scenes;
    for (const auto& s : r.scenes) scenes.append(sceneJson(s));
    o["scenes"] = scenes;
    return o;
}

Registration registrationFromJson(const QJsonObject& o, int activeScene) {
    Registration r;
    r.id = jsonString(o, "id", QString::fromStdString(r.id)).toStdString();
    r.name = jsonString(o, "name", QString::fromStdString(r.name)).toStdString();
    r.order = jsonInt(o, "order", r.order);
    r.rememberLastSceneAndPage = jsonBool(o, "rememberLastSceneAndPage", r.rememberLastSceneAndPage);
    if (o.contains("score") && o.value("score").isObject())
        r.score = scoreFromJson(o.value("score").toObject());
    // Vecchi library.json salvavano la pagina dentro ogni scena: la migrazione
    // conserva la pagina della scena attiva come pagina del brano.
    const bool hasRegistrationPage = o.contains("page");
    r.currentPage = jsonInt(o, "page", r.currentPage);
    const QJsonArray scenes = o.value("scenes").toArray();
    const int legacyScene = clampInt(activeScene, 1, kScenes);
    int legacyPage = r.currentPage;
    for (int i = 0; i < kScenes; ++i) {
        if (i < scenes.size() && scenes.at(i).isObject()) {
            const QJsonObject sceneObject = scenes.at(i).toObject();
            if (!hasRegistrationPage && i + 1 == legacyScene)
                legacyPage = jsonInt(sceneObject, "page", legacyPage);
            r.scenes[i] = sceneFromJson(sceneObject, i + 1);
        } else {
            r.scenes[i].index = i + 1;
        }
    }
    if (!hasRegistrationPage) r.currentPage = legacyPage;
    return r;
}

QJsonObject playlistJson(const Playlist& p) {
    QJsonObject o;
    o["id"] = QString::fromStdString(p.id);
    o["name"] = QString::fromStdString(p.name);
    o["currentIndex"] = p.currentIndex;
    o["wrap"] = p.wrap;
    QJsonArray items;
    for (const auto& id : p.items) items.append(QString::fromStdString(id));
    o["items"] = items;
    return o;
}

Playlist playlistFromJson(const QJsonObject& o) {
    Playlist p;
    p.id = jsonString(o, "id", QString::fromStdString(p.id)).toStdString();
    p.name = jsonString(o, "name", QString::fromStdString(p.name)).toStdString();
    p.currentIndex = jsonInt(o, "currentIndex", p.currentIndex);
    p.wrap = jsonBool(o, "wrap", p.wrap);
    const QJsonArray items = o.value("items").toArray();
    for (const auto& v : items) p.items.push_back(v.toString().toStdString());
    return p;
}

QJsonObject bindingJson(const MidiBinding& b) {
    QJsonObject o;
    o["id"] = b.id;
    o["action"] = QString::fromStdString(b.action);
    o["triggerType"] = QString::fromStdString(b.triggerType);
    o["channel"] = b.channel;
    o["value"] = b.value;
    o["minValue"] = b.minValue;
    o["valueRule"] = QString::fromStdString(b.valueRule);
    o["consume"] = b.consume;
    return o;
}

MidiBinding bindingFromJson(const QJsonObject& o) {
    MidiBinding b;
    b.id = jsonInt(o, "id", b.id);
    b.action = jsonString(o, "action", QString::fromStdString(b.action)).toStdString();
    b.triggerType = jsonString(o, "triggerType", QString::fromStdString(b.triggerType)).toStdString();
    b.channel = jsonInt(o, "channel", b.channel);
    b.value = jsonInt(o, "value", b.value);
    b.minValue = jsonInt(o, "minValue", b.minValue);
    b.valueRule = jsonString(o, "valueRule", QString::fromStdString(b.valueRule)).toStdString();
    b.consume = jsonBool(o, "consume", b.consume);
    return b;
}

QJsonObject settingsJson(const AppSettings& s) {
    QJsonObject root;
    root["version"] = s.version;
    QJsonObject audio;
    audio["deviceId"] = QString::fromStdString(s.audio.deviceId);
    audio["api"] = QString::fromStdString(s.audio.api);
    audio["sampleRate"] = s.audio.sampleRate;
    audio["bufferFrames"] = s.audio.bufferFrames;
    audio["polyphony"] = s.audio.maxPolyphony;
    root["audio"] = audio;
    QJsonArray midiInputs;
    for (const auto& input : s.midiInputs) midiInputs.append(QString::fromStdString(input));
    root["midiInputs"] = midiInputs;
    root["activeSoundFontId"] = QString::fromStdString(s.activeSoundFontId);
    root["activeRegistrationIndex"] = s.activeRegistrationIndex;
    root["activeScene"] = s.activeScene;
    root["globalTranspose"] = s.globalTranspose;

    QJsonArray fonts;
    for (const auto& f : s.soundFonts) {
        QJsonObject o;
        o["id"] = QString::fromStdString(f.id);
        o["path"] = QString::fromStdString(f.path);
        o["displayName"] = QString::fromStdString(f.displayName);
        o["valid"] = f.valid;
        fonts.append(o);
    }
    root["soundFonts"] = fonts;

    QJsonArray regs;
    for (const auto& r : s.registrations) regs.append(registrationJson(r));
    root["registrations"] = regs;
    QJsonArray pls;
    for (const auto& p : s.playlists) pls.append(playlistJson(p));
    root["playlists"] = pls;
    QJsonArray binds;
    for (const auto& b : s.bindings) binds.append(bindingJson(b));
    root["bindings"] = binds;

    QJsonObject ui;
    ui["scoreFullscreen"] = s.ui.scoreFullscreen;
    ui["scoreDetached"] = s.ui.scoreDetached;
    ui["linesPerPage"] = s.ui.linesPerPage;
    ui["charsPerLine"] = s.ui.charsPerLine;
    ui["rememberLastSceneAndPage"] = s.ui.rememberLastSceneAndPage;
    ui["playlistWrap"] = s.ui.playlistWrap;
    root["ui"] = ui;
    return root;
}

void settingsFromJson(const QJsonObject& root, AppSettings& s) {
    s.version = jsonInt(root, "version", s.version);
    const QJsonObject audio = root.value("audio").toObject();
    s.audio.deviceId = jsonString(audio, "deviceId", QString::fromStdString(s.audio.deviceId)).toStdString();
    s.audio.api = jsonString(audio, "api", QString::fromStdString(s.audio.api)).toStdString();
    s.audio.sampleRate = jsonInt(audio, "sampleRate", s.audio.sampleRate);
    s.audio.bufferFrames = jsonInt(audio, "bufferFrames", s.audio.bufferFrames);
    s.audio.maxPolyphony = jsonInt(audio, "polyphony", s.audio.maxPolyphony);
    s.midiInputs.clear();
    const QJsonArray midiInputs = root.value("midiInputs").toArray();
    for (const auto& v : midiInputs)
        if (v.isString()) s.midiInputs.push_back(v.toString().toStdString());
    if (s.midiInputs.empty() && root.contains("midiInput")) {
        const std::string legacy = jsonString(root, "midiInput").toStdString();
        if (!legacy.empty()) s.midiInputs.push_back(legacy);
    }
    s.activeSoundFontId = jsonString(root, "activeSoundFontId").toStdString();
    s.activeRegistrationIndex = jsonInt(root, "activeRegistrationIndex", s.activeRegistrationIndex);
    s.activeScene = jsonInt(root, "activeScene", s.activeScene);
    s.globalTranspose = jsonInt(root, "globalTranspose", s.globalTranspose);

    const QJsonArray fonts = root.value("soundFonts").toArray();
    for (const auto& v : fonts) {
        const QJsonObject o = v.toObject();
        SoundFontRef f;
        f.id = jsonString(o, "id").toStdString();
        f.path = jsonString(o, "path").toStdString();
        f.displayName = jsonString(o, "displayName").toStdString();
        f.valid = jsonBool(o, "valid", false);
        s.soundFonts.push_back(f);
    }
    const QJsonArray regs = root.value("registrations").toArray();
    for (const auto& v : regs) {
        if (v.isObject())
            s.registrations.push_back(registrationFromJson(v.toObject(), s.activeScene));
    }
    const QJsonArray pls = root.value("playlists").toArray();
    for (const auto& v : pls) {
        if (v.isObject()) s.playlists.push_back(playlistFromJson(v.toObject()));
    }
    const QJsonArray binds = root.value("bindings").toArray();
    for (const auto& v : binds) {
        if (v.isObject()) s.bindings.push_back(bindingFromJson(v.toObject()));
    }
    const QJsonObject ui = root.value("ui").toObject();
    s.ui.scoreFullscreen = jsonBool(ui, "scoreFullscreen", s.ui.scoreFullscreen);
    s.ui.scoreDetached = jsonBool(ui, "scoreDetached", s.ui.scoreDetached);
    s.ui.linesPerPage = jsonInt(ui, "linesPerPage", s.ui.linesPerPage);
    s.ui.charsPerLine = jsonInt(ui, "charsPerLine", s.ui.charsPerLine);
    s.ui.rememberLastSceneAndPage = jsonBool(ui, "rememberLastSceneAndPage", s.ui.rememberLastSceneAndPage);
    s.ui.playlistWrap = jsonBool(ui, "playlistWrap", s.ui.playlistWrap);
    normalizeSettings(s);
}

void ensureBuiltinFonts(AppSettings& s) {
    for (const auto& b : builtinSoundFonts()) {
        const QString path = builtinSoundFontPath(b.file);
        if (!QFile::exists(path)) continue;
        const bool exists = std::any_of(s.soundFonts.begin(), s.soundFonts.end(),
                                        [&](const SoundFontRef& f) { return f.id == b.id; });
        if (exists) continue;
        SoundFontRef f;
        f.id = b.id;
        f.path = path.toStdString();
        f.displayName = b.displayName;
        f.valid = true;
        s.soundFonts.push_back(f);
    }
    // Migrazione dalle versioni con un solo SoundFont "default".
    if (s.activeSoundFontId == "default") s.activeSoundFontId = "builtin-fluid3-sf3";
    s.soundFonts.erase(
        std::remove_if(s.soundFonts.begin(), s.soundFonts.end(),
                       [](const SoundFontRef& f) { return f.id == "default"; }),
        s.soundFonts.end());

    const auto active = std::find_if(
        s.soundFonts.begin(), s.soundFonts.end(),
        [&](const SoundFontRef& f) { return f.id == s.activeSoundFontId; });
    if (active == s.soundFonts.end() ||
        (active->path.empty() || !QFile::exists(QString::fromStdString(active->path)))) {
        s.activeSoundFontId = "builtin-fluid3-sf3";
    }
}

}  // namespace

AppSettings defaultSettings() {
    AppSettings s;
    Registration r;
    r.id = makeUuid();
    r.name = "Nuovo brano";
    r.order = 0;
    for (int i = 0; i < kScenes; ++i) r.scenes[i].index = i + 1;
    r.scenes[0].name = "Scena 1";
    s.registrations.push_back(r);
    s.activeRegistrationIndex = 0;

    Playlist p;
    p.id = makeUuid();
    p.name = "Set di default";
    p.items.push_back(r.id);
    s.playlists.push_back(p);

    int id = 1;
    s.bindings.push_back(binding(id++, "Scena successiva", "CC", 81));
    s.bindings.push_back(binding(id++, "Scena precedente", "CC", 80));
    s.bindings.push_back(binding(id++, "Registrazione successiva", "CC", 82));
    s.bindings.push_back(binding(id++, "Registrazione precedente", "CC", 83));
    s.bindings.push_back(binding(id++, "Pagina successiva", "CC", 84));
    s.bindings.push_back(binding(id++, "Pagina precedente", "CC", 85));
    s.bindings.push_back(binding(id++, "Playlist successiva", "CC", 86));
    s.bindings.push_back(binding(id++, "Playlist precedente", "CC", 87));
    s.bindings.push_back(binding(id++, "Panic (all notes off)", "CC", 120));
    for (int i = 0; i < kScenes; ++i) {
        const int scene = i + 1;
        const std::string action = actionName(static_cast<Action>(
            static_cast<int>(Action::Scene1) + i));
        s.bindings.push_back(binding(id++, action, "KEY", sceneKeyCode(scene)));
        s.bindings.push_back(binding(id++, action, "CC", sceneCc(scene)));
    }
    s.bindings.push_back(binding(id++, "Pagina successiva", "KEY", 0x22));       // PgDn
    s.bindings.push_back(binding(id++, "Pagina precedente", "KEY", 0x21));       // PgUp
    s.bindings.push_back(binding(id++, "Registrazione successiva", "KEY", 0x100 | 0x22));
    s.bindings.push_back(binding(id++, "Registrazione precedente", "KEY", 0x100 | 0x21));
    s.bindings.push_back(binding(id++, "Playlist successiva", "KEY", 0x300 | 0x22));
    s.bindings.push_back(binding(id++, "Playlist precedente", "KEY", 0x300 | 0x21));
    s.bindings.push_back(binding(id++, "Panic (all notes off)", "KEY", 0x1B));   // Esc
    ensureBuiltinFonts(s);
    normalizeSettings(s);
    return s;
}

QString dataDirectory() {
    const QString dir = appDataRoot() + QStringLiteral("/SoundfontMidiPerformer");
    QDir().mkpath(dir);
    QDir().mkpath(dir + QStringLiteral("/imported"));
    return dir;
}

std::vector<BuiltinSoundFont> builtinSoundFonts() {
    return {
        {"builtin-tim", "TimGM6mb.sf2",
         "TimGM6mb - leggero (5.7 MB, RAM bassa)"},
        {"builtin-fluid3-sf3", "FluidR3.sf3",
         "FluidR3 SF3 - bilanciato (20 MB, RAM media)"},
        {"builtin-musescore", "MuseScore_General.sf3",
         "MuseScore General - ricco (40 MB, RAM alta)"},
        {"builtin-fluid3-full", "FluidR3_GM.sf2",
         "FluidR3 GM SF2 - qualita alta (148 MB, RAM alta)"},
        {"builtin-musescore-hq", "MuseScore_General_HQ.sf3",
         "MuseScore General HQ - massima qualita (82 MB, RAM molto elevata)"},
    };
}

QString builtinSoundFontPath(const std::string& file) {
    const QByteArray env = qgetenv("SOUNDFONTMIDIPERFORMER_APP_DIR");
    const QString dir = env.isEmpty() ? dataDirectory()
                                      : QString::fromLocal8Bit(env.constData());
    return dir + QStringLiteral("/soundfonts/") + QString::fromStdString(file);
}

QString libraryPath() { return dataDirectory() + QStringLiteral("/library.json"); }
QString logPath() { return dataDirectory() + QStringLiteral("/soundfontmidiperformer.log"); }

void normalizeSettings(AppSettings& s) {
    // Migrazione silenziosa delle configurazioni precedenti: l'unico backend supportato è WASAPI.
    s.audio.api = "WASAPI";
    s.audio.sampleRate = (s.audio.sampleRate == 44100 || s.audio.sampleRate == 48000)
                             ? s.audio.sampleRate : 48000;
    s.audio.bufferFrames = clampInt(s.audio.bufferFrames, 64, 512);
    s.audio.maxPolyphony = clampInt(s.audio.maxPolyphony, 16, 256);
    s.ui.linesPerPage = clampInt(s.ui.linesPerPage, 10, 200);
    s.ui.charsPerLine = clampInt(s.ui.charsPerLine, 40, 300);
    s.globalTranspose = clampInt(s.globalTranspose, -kMaxTranspose, kMaxTranspose);
    s.activeScene = clampInt(s.activeScene, 1, kScenes);
    for (auto& r : s.registrations) {
        if (r.id.empty()) r.id = makeUuid();
        r.currentPage = std::max(1, r.currentPage);
        for (int i = 0; i < kScenes; ++i) r.scenes[i].index = i + 1;
        for (auto& sc : r.scenes) {
            sc.global.reverbType = clampInt(sc.global.reverbType, 0, 3);
            sc.global.chorusDepth = clampInt(sc.global.chorusDepth, 1, 3);
            for (auto& t : sc.tracks) {
                t.receiveChannel = clampInt(t.receiveChannel, 0, 16);
                t.program = clampInt(t.program, 1, 128);
                t.volume = clampInt(t.volume, 0, 127);
                t.expression = clampInt(t.expression, 0, 127);
                t.pan = clampInt(t.pan, -63, 63);
                t.reverbSend = clampInt(t.reverbSend, 0, 127);
                t.chorusSend = clampInt(t.chorusSend, 0, 127);
                t.splitLeft = clampInt(t.splitLeft, 0, 127);
                t.splitRight = clampInt(t.splitRight, 0, 127);
                if (t.splitLeft > t.splitRight) std::swap(t.splitLeft, t.splitRight);
                t.transpose = clampInt(t.transpose, -kMaxTranspose, kMaxTranspose);
            }
        }
    }
    for (auto& p : s.playlists) {
        if (p.id.empty()) p.id = makeUuid();
        p.currentIndex = std::max(0, p.currentIndex);
    }
    ensureSceneBindings(s);
    std::sort(s.bindings.begin(), s.bindings.end(),
              [](const MidiBinding& a, const MidiBinding& b) { return a.id < b.id; });
}

AppSettings loadSettings(std::string* error) {
    AppSettings s = defaultSettings();
    QFile f(libraryPath());
    if (!f.exists()) return s;
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = "Impossibile leggere library.json";
        return s;
    }
    const QByteArray data = f.readAll();
    f.close();
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = QString("JSON non valido: %1").arg(parseError.errorString()).toStdString();
        return defaultSettings();
    }
    const QJsonObject root = doc.object();
    if (jsonInt(root, "version", 0) > 1) {
        if (error) *error = "Versione del file di configurazione non supportata";
        return defaultSettings();
    }
    // I default forniscono la struttura di base; il file la sovrascrive.
    AppSettings loaded;
    loaded.version = 1;
    settingsFromJson(root, loaded);
    ensureBuiltinFonts(loaded);
    return loaded;
}

bool saveSettings(const AppSettings& settings, std::string* error) {
    AppSettings copy = settings;
    normalizeSettings(copy);
    QSaveFile f(libraryPath());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = "Impossibile scrivere library.json";
        return false;
    }
    const QByteArray data = QJsonDocument(settingsJson(copy)).toJson(QJsonDocument::Indented);
    if (f.write(data) != data.size()) {
        if (error) *error = "Scrittura di library.json incompleta";
        return false;
    }
    if (!f.commit()) {
        if (error) *error = "Commit atomico di library.json fallito";
        return false;
    }
    return true;
}

QJsonObject settingsToJson(const AppSettings& settings) { return settingsJson(settings); }

void applySettingsJson(const QJsonObject& root, AppSettings& settings) {
    settingsFromJson(root, settings);
}

void logMessage(const std::string& message) {
    std::ofstream out(logPath().toStdString(), std::ios::app);
    if (!out) return;
    out << QDateTime::currentDateTime().toString(Qt::ISODate).toStdString() << " "
        << message << '\n';
}

}  // namespace sint
