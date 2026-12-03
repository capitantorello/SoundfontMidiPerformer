#include "Pack.h"

#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>

#include <algorithm>
#include <map>
#include <sstream>

#include "Library.h"
#include "Zip.h"

namespace sint {
namespace {

constexpr int kFormatVersion = 1;

std::vector<std::uint8_t> readFileBytes(const std::string& path, std::string* error) {
    QFile f(QString::fromStdString(path));
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = "Impossibile leggere " + path;
        return {};
    }
    const QByteArray data = f.readAll();
    f.close();
    return std::vector<std::uint8_t>(data.constBegin(), data.constEnd());
}

std::string extensionOf(const std::string& path) {
    const QFileInfo info(QString::fromStdString(path));
    const QString suffix = info.suffix().toLower();
    if (suffix == "pdf") return "pdf";
    if (suffix == "txt") return "txt";
    if (suffix == "jpeg") return "jpg";
    if (suffix == "jpg") return "jpg";
    if (suffix == "png") return "png";
    if (suffix == "sf2") return "sf2";
    if (suffix == "sf3") return "sf3";
    return "bin";
}

std::vector<ZipEntry>::iterator findEntry(std::vector<ZipEntry>& entries, const std::string& name) {
    return std::find_if(entries.begin(), entries.end(),
                        [&](const ZipEntry& e) { return e.name == name; });
}

QJsonArray entriesJson(const std::vector<ZipEntry>& entries) {
    QJsonArray out;
    for (const auto& e : entries) {
        QJsonObject o;
        o["path"] = QString::fromStdString(e.name);
        o["bytes"] = static_cast<qint64>(e.data.size());
        o["sha256"] = QString::fromStdString(sha256Hex(e.data));
        out.append(o);
    }
    return out;
}

bool verifyEntries(const std::vector<ZipEntry>& entries, const QJsonArray& described,
                   std::string* error) {
    for (const auto& v : described) {
        const QJsonObject o = v.toObject();
        const std::string name = o.value("path").toString().toStdString();
        const qint64 bytes = static_cast<qint64>(o.value("bytes").toDouble());
        const std::string hash = o.value("sha256").toString().toStdString();
        auto it = std::find_if(entries.begin(), entries.end(),
                               [&](const ZipEntry& e) { return e.name == name; });
        if (it == entries.end()) {
            if (error) *error = "Voce mancante nell'archivio: " + name;
            return false;
        }
        if (it->data.size() != static_cast<std::size_t>(bytes) || sha256Hex(it->data) != hash) {
            if (error) *error = "Checksum non valido per " + name;
            return false;
        }
    }
    return true;
}

std::string packId() { return makeUuid(); }

}  // namespace

bool exportPack(const std::string& path, const AppSettings& settings,
                const ExportOptions& options, std::vector<std::string>* warnings,
                std::string* error) {
    AppSettings subset = settings;
    subset.audio = AudioSettings{};
    subset.midiInputs.clear();
    subset.bindings.clear();
    subset.ui = UiSettings{};
    subset.activeRegistrationIndex = -1;
    subset.activeScene = 1;

    std::vector<Registration> selectedRegs;
    for (const auto& r : settings.registrations) {
        if (options.all || options.registrationIds.count(r.id)) selectedRegs.push_back(r);
    }
    std::set<std::string> includedIds;
    for (const auto& r : selectedRegs) includedIds.insert(r.id);

    std::vector<Playlist> selectedPlaylists;
    for (const auto& p : settings.playlists) {
        bool include = options.all || options.registrationIds.count(p.id);
        if (!include) {
            for (const auto& id : p.items) {
                if (options.registrationIds.count(id)) { include = true; break; }
            }
        }
        if (!include) continue;
        Playlist copy = p;
        for (const auto& id : copy.items) {
            if (!includedIds.count(id)) {
                const auto it = std::find_if(settings.registrations.begin(), settings.registrations.end(),
                                             [&](const Registration& r) { return r.id == id; });
                if (it != settings.registrations.end()) {
                    selectedRegs.push_back(*it);
                    includedIds.insert(id);
                    if (warnings) warnings->push_back("Incluso brano referenziato dalla playlist: " + it->name);
                }
            }
        }
        selectedPlaylists.push_back(copy);
    }
    subset.registrations = selectedRegs;
    subset.playlists = selectedPlaylists;

    std::vector<ZipEntry> entries;
    for (const auto& r : subset.registrations) {
        if (r.score) {
            const ScoreRef& s = *r.score;
            if (options.includeScores && !s.path.empty() && QFile::exists(QString::fromStdString(s.path))) {
                auto it = findEntry(entries, "scores/" + s.scoreId + "." + extensionOf(s.path));
                if (it == entries.end()) {
                    std::string readError;
                    auto data = readFileBytes(s.path, &readError);
                    if (!readError.empty()) {
                        if (warnings) warnings->push_back(readError);
                    } else {
                        std::string name = "scores/" + s.scoreId + "." + extensionOf(s.path);
                        entries.push_back({name, data});
                    }
                }
            } else if (!s.path.empty()) {
                if (warnings) warnings->push_back("Spartito non incorporato (file mancante o opzione disattiva): " + s.path);
            }
        }
    }
    // Aggiorna i riferimenti embeddedPath/sha256 nei brani esportati.
    for (auto& r : subset.registrations) {
        if (!r.score) continue;
        const std::string name = "scores/" + r.score->scoreId + "." + extensionOf(r.score->path);
        auto it = findEntry(entries, name);
        if (it != entries.end()) {
            r.score->embeddedPath = name;
            r.score->sha256 = sha256Hex(it->data);
        } else {
            r.score->embeddedPath.clear();
        }
    }
    if (options.includeSoundFonts && !subset.activeSoundFontId.empty()) {
        auto it = std::find_if(subset.soundFonts.begin(), subset.soundFonts.end(),
                               [&](const SoundFontRef& f) { return f.id == subset.activeSoundFontId; });
        if (it != subset.soundFonts.end() && !it->path.empty()) {
            if (!QFile::exists(QString::fromStdString(it->path))) {
                if (warnings) warnings->push_back("SoundFont non trovato: " + it->path);
            } else {
                std::string readError;
                auto data = readFileBytes(it->path, &readError);
                if (!readError.empty()) {
                    if (warnings) warnings->push_back(readError);
                } else {
                    entries.push_back({"soundfonts/" + it->id + "." + extensionOf(it->path), data});
                }
            }
        }
    }

    const auto toBytes = [](const QByteArray& data) {
        return std::vector<std::uint8_t>(data.constBegin(), data.constEnd());
    };
    QJsonObject lib = settingsToJson(subset);
    // Il traspose globale è una preferenza dell'app, non uno snapshot di scena:
    // resta fuori dal pack. Il traspose per traccia è salvato dentro ogni scena.
    for (const char* key : {"audio", "midiInput", "midiInputs", "bindings", "ui", "globalTranspose",
                            "activeRegistrationIndex", "activeScene"})
        lib.remove(QString::fromLatin1(key));
    lib["formatVersion"] = kFormatVersion;
    entries.push_back({"library.json", toBytes(QJsonDocument(lib).toJson(QJsonDocument::Indented))});

    QJsonObject manifest;
    manifest["formatVersion"] = kFormatVersion;
    manifest["appVersion"] = QStringLiteral("1.0");
    manifest["exportedAt"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    manifest["scope"] = QString::fromLatin1(options.all ? "ALL" : "SELECTION");
    QJsonObject opt;
    opt["includeScores"] = options.includeScores;
    opt["includeSoundFonts"] = options.includeSoundFonts;
    manifest["options"] = opt;
    QJsonObject counts;
    counts["registrations"] = static_cast<int>(subset.registrations.size());
    counts["playlists"] = static_cast<int>(subset.playlists.size());
    counts["scores"] = static_cast<int>(std::count_if(entries.begin(), entries.end(),
                                        [](const ZipEntry& e) { return e.name.rfind("scores/", 0) == 0; }));
    counts["soundFonts"] = static_cast<int>(std::count_if(entries.begin(), entries.end(),
                                          [](const ZipEntry& e) { return e.name.rfind("soundfonts/", 0) == 0; }));
    manifest["counts"] = counts;
    manifest["entries"] = entriesJson(entries);
    entries.push_back({"manifest.json", toBytes(QJsonDocument(manifest).toJson(QJsonDocument::Indented))});

    return writeZip(path, entries, error);
}

bool inspectPack(const std::string& path, PackPreview* preview, std::string* error) {
    std::vector<ZipEntry> entries;
    if (!readZip(path, entries, error)) return false;
    auto manifestIt = findEntry(entries, "manifest.json");
    auto libraryIt = findEntry(entries, "library.json");
    if (manifestIt == entries.end() || libraryIt == entries.end()) {
        if (error) *error = "Archivio .scenepack incompleto";
        return false;
    }
    QJsonParseError pe{};
    const QJsonDocument md = QJsonDocument::fromJson(
        QByteArray(reinterpret_cast<const char*>(manifestIt->data.data()),
                   static_cast<int>(manifestIt->data.size())), &pe);
    if (pe.error != QJsonParseError::NoError || !md.isObject()) {
        if (error) *error = "manifest.json non valido";
        return false;
    }
    const QJsonObject m = md.object();
    const int version = m.value("formatVersion").toInt();
    if (version > kFormatVersion) {
        if (error) *error = "Versione del .scenepack non supportata: " + std::to_string(version);
        return false;
    }
    if (!verifyEntries(entries, m.value("entries").toArray(), error)) return false;

    if (preview) {
        *preview = PackPreview{};
        preview->formatVersion = version;
        preview->appVersion = m.value("appVersion").toString().toStdString();
        const QJsonObject c = m.value("counts").toObject();
        preview->registrations = c.value("registrations").toInt();
        preview->playlists = c.value("playlists").toInt();
        preview->scores = c.value("scores").toInt();
        preview->soundFonts = c.value("soundFonts").toInt();
        preview->bytes = 0;
        for (const auto& e : entries) preview->bytes += e.data.size();
    }
    return true;
}

bool importPack(const std::string& path, AppSettings& settings, ImportMode mode,
                ConflictPolicy policy, std::vector<std::string>* warnings,
                std::string* error) {
    PackPreview preview;
    if (!inspectPack(path, &preview, error)) return false;
    if (preview.bytes > 2ULL * 1024 * 1024 * 1024) {
        if (error) *error = "Archivio di dimensione superiore a 2 GB";
        return false;
    }
    std::vector<ZipEntry> entries;
    if (!readZip(path, entries, error)) return false;
    const auto libIt = findEntry(entries, "library.json");
    if (libIt == entries.end()) {
        if (error) *error = "library.json mancante";
        return false;
    }

    AppSettings incoming;
    incoming.version = 1;
    QJsonParseError pe{};
    const QJsonDocument doc = QJsonDocument::fromJson(
        QByteArray(reinterpret_cast<const char*>(libIt->data.data()),
                   static_cast<int>(libIt->data.size())), &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = "library.json non valido";
        return false;
    }
    applySettingsJson(doc.object(), incoming);

    const QString importDir = QDir(dataDirectory()).filePath(
        QStringLiteral("imported/") + QString::fromStdString(packId()));
    QDir().mkpath(importDir + QStringLiteral("/scores"));
    QDir().mkpath(importDir + QStringLiteral("/soundfonts"));

    for (auto& r : incoming.registrations) {
        if (!r.score) continue;
        if (r.score->embeddedPath.empty()) {
            if (warnings) warnings->push_back("Spartito non incorporato per " + r.name);
            continue;
        }
        const auto it = findEntry(entries, r.score->embeddedPath);
        if (it == entries.end()) {
            if (warnings) warnings->push_back("File spartito mancante nell'archivio per " + r.name);
            continue;
        }
        const QString target = importDir + QStringLiteral("/scores/") +
            QString::fromStdString(r.score->scoreId) + QStringLiteral(".") +
            QString::fromStdString(extensionOf(r.score->embeddedPath));
        QFile f(target);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
            f.write(reinterpret_cast<const char*>(it->data.data()),
                    static_cast<qint64>(it->data.size())) != static_cast<qint64>(it->data.size())) {
            if (error) *error = "Impossibile estrarre lo spartito per " + r.name;
            return false;
        }
        f.close();
        r.score->path = target.toStdString();
        r.score->embeddedPath = "scores/" + r.score->scoreId + "." + extensionOf(r.score->embeddedPath);
    }

    for (auto& f : incoming.soundFonts) {
        std::string entryName;
        for (const auto& e : entries)
            if (e.name.rfind("soundfonts/" + f.id, 0) == 0) { entryName = e.name; break; }
        if (entryName.empty()) {
            if (warnings) warnings->push_back("SoundFont non incorporato: " + f.displayName);
            continue;
        }
        const auto it = findEntry(entries, entryName);
        const QString target = importDir + QStringLiteral("/soundfonts/") +
            QString::fromStdString(f.id) + QStringLiteral(".") +
            QString::fromStdString(extensionOf(entryName));
        QFile out(target);
        if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
            out.write(reinterpret_cast<const char*>(it->data.data()),
                      static_cast<qint64>(it->data.size())) != static_cast<qint64>(it->data.size())) {
            if (error) *error = "Impossibile estrarre il SoundFont " + f.displayName;
            return false;
        }
        out.close();
        f.path = target.toStdString();
        f.valid = true;
    }

    if (mode == ImportMode::Replace) {
        const QString backup = dataDirectory() + QStringLiteral("/library.backup.json");
        QFile::remove(backup);
        QFile::copy(libraryPath(), backup);
        settings.registrations = incoming.registrations;
        settings.playlists = incoming.playlists;
        for (const auto& f : incoming.soundFonts) settings.soundFonts.push_back(f);
        if (!settings.activeSoundFontId.empty() &&
            std::none_of(settings.soundFonts.begin(), settings.soundFonts.end(),
                         [&](const SoundFontRef& f) { return f.id == settings.activeSoundFontId; })) {
            settings.activeSoundFontId.clear();
        }
    } else {
        std::map<std::string, std::string> idMap;
        std::map<std::string, const Registration*> existing;
        for (const auto& r : settings.registrations) existing[r.id] = &r;

        for (auto& r : incoming.registrations) {
            const auto oldId = r.id;
            const auto it = existing.find(oldId);
            if (it == existing.end()) {
                idMap[oldId] = r.id;
                settings.registrations.push_back(r);
                continue;
            }
            switch (policy) {
                case ConflictPolicy::KeepExisting:
                    idMap[oldId] = oldId;
                    if (warnings) warnings->push_back("Brano mantenuto: " + r.name);
                    break;
                case ConflictPolicy::Replace: {
                    auto pos = std::find_if(settings.registrations.begin(), settings.registrations.end(),
                                            [&](const Registration& x) { return x.id == oldId; });
                    *pos = r;
                    idMap[oldId] = oldId;
                    break;
                }
                case ConflictPolicy::CreateCopy:
                default:
                    r.id = makeUuid();
                    r.name += " (copia)";
                    idMap[oldId] = r.id;
                    settings.registrations.push_back(r);
                    break;
            }
        }
        for (auto& f : incoming.soundFonts)
            if (std::none_of(settings.soundFonts.begin(), settings.soundFonts.end(),
                             [&](const SoundFontRef& x) { return x.id == f.id; }))
                settings.soundFonts.push_back(f);
        std::set<std::string> playlistIds;
        for (const auto& p : settings.playlists) playlistIds.insert(p.id);
        for (auto& p : incoming.playlists) {
            if (playlistIds.count(p.id)) p.id = makeUuid();
            for (auto& item : p.items) {
                const auto it = idMap.find(item);
                if (it != idMap.end()) item = it->second;
                else if (warnings) warnings->push_back("Riferimento a brano non presente: " + item);
            }
            std::vector<std::string> valid;
            for (const auto& item : p.items)
                if (std::any_of(settings.registrations.begin(), settings.registrations.end(),
                                [&](const Registration& r) { return r.id == item; }))
                    valid.push_back(item);
            p.items = valid;
            p.currentIndex = p.items.empty() ? 0 : std::min(p.currentIndex,
                                                            static_cast<int>(p.items.size()) - 1);
            settings.playlists.push_back(p);
        }
    }
    normalizeSettings(settings);
    if (!saveSettings(settings, error)) return false;
    logMessage("Importato .scenepack: " + path);
    return true;
}

}  // namespace sint
