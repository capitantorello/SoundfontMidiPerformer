#include "MidiFile.h"

#include <QByteArray>
#include <QFile>
#include <QFileInfo>
#include <QString>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <limits>

namespace sint {
namespace {

std::uint32_t be32(const std::vector<std::uint8_t>& data, std::size_t pos) {
    return (static_cast<std::uint32_t>(data[pos]) << 24) |
           (static_cast<std::uint32_t>(data[pos + 1]) << 16) |
           (static_cast<std::uint32_t>(data[pos + 2]) << 8) |
           static_cast<std::uint32_t>(data[pos + 3]);
}

std::uint16_t be16(const std::vector<std::uint8_t>& data, std::size_t pos) {
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(data[pos]) << 8) |
                                      static_cast<std::uint16_t>(data[pos + 1]));
}

long long addTick(long long tick, long long delta) {
    const long long limit = std::numeric_limits<long long>::max() / 4;
    return tick > limit - delta ? limit : tick + delta;
}

std::string trimText(const std::string& value) {
    std::size_t begin = 0;
    while (begin < value.size() &&
           std::isspace(static_cast<unsigned char>(value[begin])) != 0) ++begin;
    std::size_t end = value.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1])) != 0) --end;
    return value.substr(begin, end - begin);
}

bool looksLikeKaraokeText(const MidiMetaText& text) {
    if (text.type == 5) return true;
    if (text.type != 1 || text.tick <= 0 || text.text.find('/') == std::string::npos) return false;
    if (std::none_of(text.text.begin(), text.text.end(), [](unsigned char c) {
            return std::isalpha(c) != 0;
        }))
        return false;
    const std::string trimmed = trimText(text.text);
    if (trimmed.empty()) return false;
    // Le parole dei .kar storici finiscono con '/' oppure concatenano più
    // frammenti con '/'. Un semplice "C / G" è invece un accordo alternato.
    return trimmed.back() == '/' ||
           std::count(trimmed.begin(), trimmed.end(), '/') >= 2;
}

bool readVarLen(const std::vector<std::uint8_t>& data, std::size_t& pos, std::size_t end,
                long long* value) {
    unsigned long long result = 0;
    for (int i = 0; i < 4; ++i) {
        if (pos >= end) return false;
        const std::uint8_t byte = data[pos++];
        result = (result << 7) | (byte & 0x7F);
        if ((byte & 0x80) == 0) {
            *value = static_cast<long long>(std::min<unsigned long long>(
                result, static_cast<unsigned long long>(std::numeric_limits<long long>::max() / 4)));
            return true;
        }
    }
    return false;
}

std::string metaText(const std::vector<std::uint8_t>& data, std::size_t start, std::size_t length) {
    std::size_t actual = length;
    while (actual > 0 && data[start + actual - 1] == 0) --actual;
    return std::string(reinterpret_cast<const char*>(data.data() + start), actual);
}

bool parseTrack(const std::vector<std::uint8_t>& data, std::size_t begin, std::size_t end,
                bool firstTrack, ParsedMidi* out, std::string* error) {
    std::size_t pos = begin;
    long long tick = 0;
    int runningStatus = -1;
    // Per canale/nota c'è uno stack: in caso di retrigger il Note Off chiude
    // l'ultima nota aperta, come fa il Note Tracker del motore live.
    std::vector<std::vector<std::size_t>> open(16 * 128);

    while (pos < end) {
        long long delta = 0;
        if (!readVarLen(data, pos, end, &delta)) {
            if (error) *error = "delta-time MIDI non valido";
            return false;
        }
        tick = addTick(tick, delta);
        if (pos >= end) {
            if (error) *error = "evento MIDI troncato";
            return false;
        }

        const std::uint8_t status = data[pos];
        if (status == 0xFF) {
            ++pos;
            if (pos >= end) {
                if (error) *error = "meta event troncato";
                return false;
            }
            const std::uint8_t type = data[pos++];
            long long length = 0;
            if (!readVarLen(data, pos, end, &length)) {
                if (error) *error = "lunghezza meta event non valida";
                return false;
            }
            if (length < 0 || static_cast<unsigned long long>(length) > end - pos) {
                if (error) *error = "meta event fuori dal tracciamento";
                return false;
            }
            const std::size_t start = pos;
            const std::size_t len = static_cast<std::size_t>(length);
            pos += len;

            if (type == 0x51 && len >= 3) {
                const int micros = (static_cast<int>(data[start]) << 16) |
                                   (static_cast<int>(data[start + 1]) << 8) |
                                   static_cast<int>(data[start + 2]);
                if (micros > 0) out->tempos.push_back({tick, micros});
            } else if (type == 0x58 && len >= 2) {
                const int exponent = std::min<int>(8, data[start + 1]);
                out->timeSignatures.push_back({tick, std::max<int>(1, data[start]),
                                               1 << exponent});
            }

            if (type >= 0x01 && type <= 0x0F) {
                MidiMetaText text;
                text.tick = tick;
                text.type = type;
                text.text = metaText(data, start, len);
                out->texts.push_back(text);
                if (firstTrack && type == 0x03 && out->title.empty() && !text.text.empty())
                    out->title = text.text;
                if (firstTrack && type == 0x01 && out->title.empty() && tick == 0 &&
                    !text.text.empty())
                    out->title = text.text;
            }
            continue;
        }

        if ((status & 0x80) == 0) {
            if (runningStatus < 0) {
                if (error) *error = "running status senza stato precedente";
                return false;
            }
            // Il delta-time è già stato letto: il byte corrente è il primo dato.
        } else {
            if (status < 0xF0) runningStatus = status;
            ++pos;
        }

        if (status >= 0xF0) {
            // SysEx e system common: non producono suono e azzerano il running status.
            runningStatus = -1;
            if (status == 0xF0 || status == 0xF7) {
                long long length = 0;
                if (!readVarLen(data, pos, end, &length) || length < 0 ||
                    static_cast<unsigned long long>(length) > end - pos) {
                    if (error) *error = "SysEx non valido";
                    return false;
                }
                pos += static_cast<std::size_t>(length);
            } else if (status == 0xF1 || status == 0xF2) {
                if (pos + 1 > end) {
                    if (error) *error = "system common troncato";
                    return false;
                }
                pos += (status == 0xF2 ? 2 : 1);
            } else if (status == 0xF3) {
                if (pos >= end) {
                    if (error) *error = "system common troncato";
                    return false;
                }
                ++pos;
            }
            continue;
        }

        const int effective = (status & 0x80) ? status : runningStatus;
        const int kind = effective & 0xF0;
        const int channel = effective & 0x0F;
        const int dataBytes = (kind == 0xC0 || kind == 0xD0) ? 1 : 2;
        if (pos + dataBytes > end) {
            if (error) *error = "messaggio channel troncato";
            return false;
        }
        const int first = data[pos];
        const int second = dataBytes == 2 ? data[pos + 1] : 0;
        pos += static_cast<std::size_t>(dataBytes);

        if (kind == 0x90 && second > 0) {
            MidiNote note;
            note.startTick = tick;
            note.endTick = tick;
            note.channel = channel;
            note.note = first;
            note.velocity = second;
            out->notes.push_back(note);
            open[static_cast<std::size_t>(channel * 128 + first)].push_back(out->notes.size() - 1);
        } else if ((kind == 0x80 || (kind == 0x90 && second == 0))) {
            auto& stack = open[static_cast<std::size_t>(channel * 128 + first)];
            if (!stack.empty()) {
                out->notes[stack.back()].endTick = std::max(tick, out->notes[stack.back()].startTick);
                stack.pop_back();
            }
        } else if (kind == 0xC0) {
            MidiProgramChange change;
            change.tick = tick;
            change.channel = channel;
            change.program = first;
            out->programs.push_back(change);
        } else if (kind == 0xB0) {
            MidiControlChange control;
            control.tick = tick;
            control.channel = channel;
            control.cc = first;
            control.value = second;
            out->controls.push_back(control);
        }
        out->lastTick = std::max(out->lastTick, tick);
    }

    for (auto& stack : open) {
        for (std::size_t index : stack) out->notes[index].endTick = std::max(out->notes[index].endTick, tick);
    }
    out->lastTick = std::max(out->lastTick, tick);
    return true;
}

}  // namespace

bool isKaraokeLyricText(const MidiMetaText& text) { return looksLikeKaraokeText(text); }

bool parseMidiData(const std::vector<std::uint8_t>& data, ParsedMidi* out, std::string* error) {
    if (!out) {
        if (error) *error = "destinazione parser mancante";
        return false;
    }
    *out = ParsedMidi();
    if (data.size() < 14 || std::string(data.begin(), data.begin() + 4) != "MThd") {
        if (error) *error = "file MIDI non valido (header MThd mancante)";
        return false;
    }
    const std::uint32_t headerLength = be32(data, 4);
    if (headerLength < 6 || 8 + static_cast<std::size_t>(headerLength) > data.size()) {
        if (error) *error = "header MIDI troncato";
        return false;
    }
    out->format = be16(data, 8);
    const int tracks = be16(data, 10);
    const std::uint16_t division = be16(data, 12);
    if (out->format > 2) {
        if (error) *error = "formato SMF non supportato";
        return false;
    }
    // Il formato SMPTE usa tick assoluti: per le euristiche basta un valore
    // approssimato di tick per quarto, l'ordine degli eventi resta corretto.
    out->ticksPerQuarter = (division & 0x8000) ? 480 : std::max(1, static_cast<int>(division));

    std::size_t pos = 8 + static_cast<std::size_t>(headerLength);
    int seenTracks = 0;
    while (pos + 8 <= data.size()) {
        const std::string id(data.begin() + static_cast<std::ptrdiff_t>(pos),
                             data.begin() + static_cast<std::ptrdiff_t>(pos + 4));
        const std::uint32_t length = be32(data, pos + 4);
        pos += 8;
        if (static_cast<unsigned long long>(length) > data.size() - pos) {
            if (error) *error = "traccia MIDI troncata";
            return false;
        }
        const std::size_t begin = pos;
        const std::size_t end = begin + static_cast<std::size_t>(length);
        if (id == "MTrk") {
            if (!parseTrack(data, begin, end, seenTracks == 0, out, error)) return false;
            ++seenTracks;
        }
        pos = end;
    }
    if (seenTracks == 0) {
        if (error) *error = "nessuna traccia MIDI trovata";
        return false;
    }
    if (tracks > 0 && seenTracks < tracks) {
        // File troncati ma con almeno una traccia valida: si conserva ciò che è
        // stato letto invece di buttare via l'intero brano.
        if (error) error->clear();
    }
    const auto sortByTick = [](auto& values) {
        std::sort(values.begin(), values.end(), [](const auto& a, const auto& b) {
            return a.tick < b.tick;
        });
    };
    sortByTick(out->tempos);
    sortByTick(out->timeSignatures);

    // I testi karaoke non sono esclusivi dei .kar: rileviamo il contenuto anche
    // nei .mid, senza scambiare gli accordi con slash per lyrics.
    for (const MidiMetaText& text : out->texts) {
        if (isKaraokeLyricText(text)) {
            out->karaoke = true;
            break;
        }
    }
    return true;
}

bool parseMidiFile(const std::string& path, ParsedMidi* out, std::string* error) {
    QFile file(QString::fromStdString(path));
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = "Impossibile leggere il file MIDI: " + path;
        return false;
    }
    const QByteArray bytes = file.readAll();
    file.close();
    const std::vector<std::uint8_t> data(
        reinterpret_cast<const std::uint8_t*>(bytes.constData()),
        reinterpret_cast<const std::uint8_t*>(bytes.constData()) + bytes.size());
    const bool ok = parseMidiData(data, out, error);
    if (ok && out && QFileInfo(file).suffix().compare(QStringLiteral("kar"),
                                                      Qt::CaseInsensitive) == 0)
        out->karaoke = true;
    return ok;
}

}  // namespace sint
