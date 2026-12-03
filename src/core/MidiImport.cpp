#include "MidiImport.h"

#include <QByteArray>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QString>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <limits>
#include <map>
#include <set>
#include <utility>

#include "Library.h"
#include "MidiFile.h"
#include "Zip.h"

namespace sint {
namespace {

std::string lower(std::string value) {
    for (char& c : value) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}

std::string trim(const std::string& value) {
    std::size_t begin = 0;
    while (begin < value.size() &&
           std::isspace(static_cast<unsigned char>(value[begin]))) ++begin;
    std::size_t end = value.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1]))) --end;
    return value.substr(begin, end - begin);
}

std::string sanitize(const std::string& value) {
    std::string result;
    for (unsigned char c : value) {
        if (c == '\r' || c == '\n' || c == '\t') result.push_back(' ');
        else result.push_back(static_cast<char>(c));
    }
    return trim(result);
}

std::string capLine(const std::string& value, int maxChars) {
    const int limit = std::max(20, maxChars);
    if (static_cast<int>(value.size()) <= limit) return value;
    return value.substr(0, static_cast<std::size_t>(limit - 3)) + "...";
}

std::string join(const std::vector<std::string>& values, const std::string& separator,
                 std::size_t maxItems) {
    std::string result;
    for (std::size_t i = 0; i < std::min(values.size(), maxItems); ++i) {
        if (i > 0) result += separator;
        result += values[i];
    }
    if (values.size() > maxItems) result += " ...";
    return result;
}

bool containsAny(const std::string& value, const std::vector<std::string>& words) {
    const std::string haystack = lower(value);
    return std::any_of(words.begin(), words.end(), [&](const std::string& word) {
        return haystack.find(word) != std::string::npos;
    });
}

bool looksLikeSection(const std::string& text) {
    static const std::vector<std::string> keywords = {
        "intro", "verse", "strofa", "chorus", "refrain", "ritornello", "bridge",
        "ponte", "solo", "outro", "finale", "interlude", "interludio", "ripresa",
        "sezione", "section", "break", "drop", "coda", "tempo"};
    return containsAny(text, keywords) && text.size() <= 80;
}

// Diritti d'autore e note legali non sono parole della canzone. Il testo dei
// MIDI karaoke arriva spesso senza spazi ("Allrightsreserved"), quindi la
// ricerca avviene su una versione compatta e senza punteggiatura.
bool isCopyrightText(const std::string& text) {
    const std::string lowered = lower(text);
    std::string compact;
    for (unsigned char c : lowered)
        if (std::isalnum(c)) compact.push_back(static_cast<char>(c));
    return compact.find("allrightsreserved") != std::string::npos ||
           (compact.find("rights") != std::string::npos &&
            compact.find("reserved") != std::string::npos) ||
           compact.find("copyright") != std::string::npos ||
           lowered.find("(c)") != std::string::npos ||
           text.find("\xC2\xA9") != std::string::npos;
}

std::string classifySection(const std::string& text, int index) {
    const std::string value = lower(text);
    const auto has = [&](const std::vector<std::string>& words) { return containsAny(text, words); };
    if (has({"intro", "introduzione"})) return "Intro";
    if (has({"chorus", "refrain", "ritornello", "coro"})) return "Ritornello";
    if (has({"bridge", "ponte"})) return "Bridge";
    if (has({"outro", "finale", "coda"})) return "Finale";
    if (has({"verse", "strofa"})) return "Strofa";
    if (has({"solo"})) return "Solo";
    if (has({"interlude", "interludio", "break", "drop"})) return "Interludio";
    if (!value.empty() && value.size() <= 48 && !looksLikeSection(text)) return sanitize(text);
    return "Sezione " + std::to_string(index);
}

std::string normalizedName(const std::string& name) {
    std::string value = lower(sanitize(name));
    while (!value.empty() && std::isdigit(static_cast<unsigned char>(value.back()))) value.pop_back();
    value = trim(value);
    while (!value.empty() && (value.back() == ' ' || value.back() == '-' || value.back() == '/'))
        value.pop_back();
    if (value.empty()) return "sezione";
    if (containsAny(value, {"intro"})) return "intro";
    if (containsAny(value, {"strofa", "verse"})) return "strofa";
    if (containsAny(value, {"ritornello", "chorus", "refrain"})) return "ritornello";
    if (containsAny(value, {"bridge", "ponte"})) return "bridge";
    if (containsAny(value, {"finale", "outro", "coda"})) return "finale";
    return value;
}

bool noteOverlaps(const MidiNote& note, long long start, long long end) {
    return note.startTick < end && note.endTick >= start;
}

std::set<int> pitchClasses(const ParsedMidi& midi, long long start, long long end) {
    std::set<int> result;
    for (const MidiNote& note : midi.notes) {
        if (noteOverlaps(note, start, end)) result.insert(note.note % 12);
    }
    return result;
}

std::vector<int> activePitchClasses(const ParsedMidi& midi, long long tick, long long window) {
    std::map<int, int> histogram;
    int lowest = 127;
    for (const MidiNote& note : midi.notes) {
        if (note.startTick > tick + window || note.endTick < tick - window) continue;
        ++histogram[note.note % 12];
        lowest = std::min(lowest, note.note % 12);
    }
    std::vector<int> result;
    for (const auto& entry : histogram) result.push_back(entry.first);
    if (lowest < 127 && std::find(result.begin(), result.end(), lowest) == result.end())
        result.insert(result.begin(), lowest);
    return result;
}

// Confronto le note con i template degli accordi più comuni: scegliere la
// nota più bassa come radice produceva risultati come "Cmaug" su una normale
// successione di accordi. Il template con più note corrispondenti vince.
struct ChordTemplate {
    std::vector<int> intervals;
    const char* suffix;
};

std::string chordFromPcs(const std::vector<int>& pcs) {
    static const char* names[12] = {"C", "C#", "D", "D#", "E", "F",
                                    "F#", "G", "G#", "A", "A#", "B"};
    static const std::vector<ChordTemplate> templates = {
        {{0, 4, 7}, ""},       {{0, 3, 7}, "m"},      {{0, 4, 7, 10}, "7"},
        {{0, 3, 7, 10}, "m7"}, {{0, 4, 7, 11}, "maj7"}, {{0, 5, 7}, "sus4"},
        {{0, 3, 6}, "dim"},    {{0, 4, 8}, "aug"}};
    if (pcs.empty()) return std::string();
    const std::set<int> present(pcs.begin(), pcs.end());

    int bestScore = -1;
    int bestRoot = -1;
    std::size_t bestTemplate = templates.size();
    for (int root = 0; root < 12; ++root) {
        for (std::size_t t = 0; t < templates.size(); ++t) {
            const ChordTemplate& chord = templates[t];
            std::set<int> wanted;
            for (int interval : chord.intervals) wanted.insert((root + interval) % 12);
            int matched = 0;
            for (int pc : wanted)
                if (present.count(pc) != 0) ++matched;
            int extra = 0;
            for (int pc : present)
                if (wanted.count(pc) == 0) ++extra;
            int score = matched * 10 - extra * 2 + (present.count(root) != 0 ? 3 : 0);
            if (matched < 2) score -= 20;  // una nota sola non basta per un accordo
            if (score > bestScore) {
                bestScore = score;
                bestRoot = root;
                bestTemplate = t;
            }
        }
    }
    // Sono ammesse anche due note, ma solo se una è la radice e l'altra un
    // grado del template: due note qualsiasi non generano un accordo.
    if (bestRoot < 0 || bestTemplate >= templates.size() || bestScore < 23)
        return std::string();
    return std::string(names[bestRoot]) + templates[bestTemplate].suffix;
}

// Inferenza dagli attacchi delle note: una nota sola (la melodia) non crea un
// accordo. Vengono tenuti gli accordi che durano di più, al massimo otto,
// ordinati però secondo la posizione musicale in cui compaiono.
std::string computedChord(const ParsedMidi& midi, long long start, long long end) {
    struct Candidate {
        std::string name;
        long long first = 0;
        long long duration = 0;
    };
    std::map<long long, std::vector<int>> onsets;
    for (const MidiNote& note : midi.notes) {
        if (note.startTick < start || note.startTick >= end) continue;
        onsets[note.startTick].push_back(note.note % 12);
    }
    std::vector<Candidate> candidates;
    for (auto it = onsets.begin(); it != onsets.end(); ++it) {
        const long long tick = it->first;
        auto nextIt = it;
        ++nextIt;
        const long long next = nextIt != onsets.end() ? nextIt->first : end;
        const std::vector<int>& onsetPcs = it->second;
        std::set<int> pcs(onsetPcs.begin(), onsetPcs.end());
        for (const MidiNote& note : midi.notes)
            if (note.startTick <= tick && note.endTick >= tick) pcs.insert(note.note % 12);
        const std::string chord = chordFromPcs(std::vector<int>(pcs.begin(), pcs.end()));
        if (chord.empty()) continue;
        auto found = std::find_if(candidates.begin(), candidates.end(),
                                  [&](const Candidate& c) { return c.name == chord; });
        if (found == candidates.end()) {
            candidates.push_back({chord, tick, 0});
            found = candidates.end() - 1;
        }
        found->duration += std::max<long long>(1, next - tick);
    }
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
        if (a.duration != b.duration) return a.duration > b.duration;
        return a.first < b.first;
    });
    if (candidates.size() > 8) candidates.resize(8);
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
        return a.first < b.first;
    });
    std::vector<std::string> names;
    for (const Candidate& chord : candidates)
        if (names.empty() || names.back() != chord.name) names.push_back(chord.name);
    return join(names, " - ", names.size());
}

// Chord sostenuto in un dato istante: serve quando una riga di testo non ha
// attacchi di note propri ma l'accompagnamento è ancora attivo.
std::string chordAtTick(const ParsedMidi& midi, long long tick) {
    std::set<int> pcs;
    for (const MidiNote& note : midi.notes)
        if (note.startTick <= tick && note.endTick >= tick) pcs.insert(note.note % 12);
    return chordFromPcs(std::vector<int>(pcs.begin(), pcs.end()));
}

std::string canonicalChord(std::string token) {
    if (token.empty() || token.size() > 10) return std::string();
    while (!token.empty() && std::ispunct(static_cast<unsigned char>(token.back())) &&
           token.back() != '\'')
        token.pop_back();
    std::string root = token.substr(0, 1);
    root[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(root[0])));
    if (root != "C" && root != "D" && root != "E" && root != "F" &&
        root != "G" && root != "A" && root != "B") return std::string();
    std::size_t pos = 1;
    if (token.size() > 1 && (token[1] == '#' || token[1] == 'b')) {
        root += token[1] == '#' ? "#" : "b";
        pos = 2;
    }
    const std::string rawSuffix = lower(token.substr(pos));
    static const std::vector<std::pair<std::string, std::string>> suffixes = {
        {"maj7", "maj7"}, {"m7", "m7"}, {"min7", "m7"}, {"minor7", "m7"},
        {"dim", "dim"}, {"aug", "aug"}, {"sus4", "sus4"}, {"sus", "sus4"},
        {"minor", "m"}, {"min", "m"}, {"m", "m"}, {"maj", ""}, {"major", ""},
        {"7", "7"}, {"", ""}};
    for (const auto& entry : suffixes) {
        if (rawSuffix == entry.first) return root + entry.second;
    }
    return std::string();
}

// Riconosce accordi con basso esplicito ("C/G", "C / G", "Cmaj7/G") per
// conservarli come singola riga di accordo invece di scomporli in token.
bool isSlashChordText(const std::string& value) {
    if (value.find('/') == std::string::npos) return false;
    bool found = false;
    std::size_t begin = 0;
    while (true) {
        const std::size_t end = value.find('/', begin);
        const std::string part = trim(value.substr(begin, end == std::string::npos
                                                          ? std::string::npos
                                                          : end - begin));
        if (canonicalChord(part).empty()) return false;
        found = true;
        if (end == std::string::npos) break;
        begin = end + 1;
    }
    return found;
}

// Vero quando ogni token del testo è un accordo: in quel caso la riga va
// considerata accordo (es. "Cmaj7" o "C / G"), non testo cantato.
bool isChordText(const std::string& value) {
    bool found = false;
    std::size_t pos = 0;
    while (pos < value.size()) {
        while (pos < value.size() &&
               (std::ispunct(static_cast<unsigned char>(value[pos])) ||
                std::isspace(static_cast<unsigned char>(value[pos])))) ++pos;
        if (pos >= value.size()) break;
        const std::size_t begin = pos;
        while (pos < value.size() && !std::isspace(static_cast<unsigned char>(value[pos]))) ++pos;
        if (canonicalChord(value.substr(begin, pos - begin)).empty()) return false;
        found = true;
    }
    return found;
}

bool isLyricMeta(const ParsedMidi& midi, const MidiMetaText& text);

// I meta testo di tipo 1 possono contenere accordi. Le lyric (type 5 e quelle
// karaoke di type 1) normalmente no, ma alcuni .kar scrivono l'accordo come
// meta lyric su una riga propria (es. "\r" + "E " allo stesso tick). In quel
// caso lo accettiamo solo se è un accordo stretto e si trova a confine riga.
bool isStandaloneLyricChord(const ParsedMidi& midi, const MidiMetaText& text,
                            const std::string& line) {
    if (!midi.karaoke || !isChordText(line)) return false;
    // "/" e "\" nei testi karaoke sono separatori di sillaba/parola, non accordi.
    if (!isSlashChordText(line) &&
        (text.text.find('/') != std::string::npos || text.text.find('\\') != std::string::npos))
        return false;
    const std::string trimmed = trim(line);
    bool sameTickNewline = false;
    for (const MidiMetaText& other : midi.texts) {
        if (other.tick != text.tick || &other == &text) continue;
        for (unsigned char c : other.text)
            if (c == '\r' || c == '\n') sameTickNewline = true;
    }
    // Sillabe ambigue come "A"/"E": le accetto solo con un a capo esplicito
    // allo stesso tick, tipico dei .kar che mettono l'accordo su riga propria.
    if (trimmed.size() <= 1) return sameTickNewline;
    if (sameTickNewline) return true;
    bool prevNewline = true;
    for (const MidiMetaText& other : midi.texts) {
        if (other.tick > text.tick) break;
        if (&other == &text) break;
        if (other.text.empty()) continue;
        prevNewline = other.text.back() == '\n' || other.text.back() == '\r';
    }
    if (prevNewline) return true;
    // Accordi multi-carattere (Am, F#m7, C/G) sono quasi sempre accordi reali.
    return trimmed.size() > 1;
}

std::vector<std::string> parsedChords(const ParsedMidi& midi,
                                      long long start, long long end,
                                      std::vector<long long>* ticks = nullptr) {
    std::vector<std::string> result;
    const auto add = [&](const std::string& chord, long long tick) {
        if (chord.empty() || (!result.empty() && result.back() == chord)) return;
        result.push_back(chord);
        if (ticks) ticks->push_back(tick);
    };
    for (const MidiMetaText& text : midi.texts) {
        if (text.tick < start || text.tick >= end) continue;
        const bool type1 = text.type == 1;
        const bool type5 = text.type == 5;
        if (!type1 && !type5) continue;
        if (type1 && (isLyricMeta(midi, text) || looksLikeSection(text.text) ||
                      isCopyrightText(text.text)))
            continue;
        const std::string line = sanitize(text.text);
        if (type5) {
            if (!isStandaloneLyricChord(midi, text, line)) continue;
            if (isSlashChordText(line)) add(line, text.tick);
            else add(canonicalChord(line), text.tick);
            continue;
        }
        if (isSlashChordText(line)) {
            add(line, text.tick);
            continue;
        }
        std::size_t pos = 0;
        while (pos < text.text.size()) {
            while (pos < text.text.size() &&
                   (std::ispunct(static_cast<unsigned char>(text.text[pos])) ||
                    std::isspace(static_cast<unsigned char>(text.text[pos])))) ++pos;
            const std::size_t begin = pos;
            while (pos < text.text.size() &&
                   !std::isspace(static_cast<unsigned char>(text.text[pos]))) ++pos;
            if (begin < pos) add(canonicalChord(text.text.substr(begin, pos - begin)), text.tick);
        }
    }
    return result;
}

bool isLyricMeta(const ParsedMidi& midi, const MidiMetaText& text) {
    if (!midi.karaoke) return false;
    if (isCopyrightText(text.text)) return false;
    if (isKaraokeLyricText(text)) return true;
    if (text.type != 1 || text.tick <= 0) return false;
    // Nelle lyric di tipo 1 l'ultima sillaba spesso non ha il separatore '/'.
    // In un brano già riconosciuto come karaoke la includiamo, purché non sia
    // un accordo o un marker: "C / G" resta invece un accordo visibile.
    if (text.text.find('/') != std::string::npos) return false;
    const std::string line = sanitize(text.text);
    if (line.empty() || looksLikeSection(text.text) || isCopyrightText(line)) return false;
    return canonicalChord(line).empty();
}

std::string karaokeLyrics(const ParsedMidi& midi, long long start, long long end,
                          long long* firstTick = nullptr, long long* lastTick = nullptr) {
    struct Syllable {
        long long tick = 0;
        std::string text;  // spazi iniziali/finali conservati: segnano le parole
    };
    std::vector<Syllable> items;
    for (const MidiMetaText& text : midi.texts) {
        if (text.tick < start || text.tick >= end || !isLyricMeta(midi, text)) continue;
        std::string raw;
        for (std::size_t c = 0; c < text.text.size(); ++c) {
            const unsigned char value = static_cast<unsigned char>(text.text[c]);
            if (value == '\n') {
                raw.push_back('\n');  // a capo esplicito del file
            } else if (value == '\r') {
                if (c + 1 >= text.text.size() || text.text[c + 1] != '\n') raw.push_back('\n');
            } else if (value == '\t') {
                raw.push_back(' ');
            } else {
                raw.push_back(static_cast<char>(value));
            }
        }
        items.push_back({text.tick, raw});
    }
    if (items.empty()) return std::string();

    // Se il file non usa '/' né spazi, un intervallo molto più lungo del
    // normale tra due sillabe segnala comunque l'inizio di una nuova parola.
    std::vector<long long> gaps;
    for (std::size_t i = 1; i < items.size(); ++i)
        gaps.push_back(items[i].tick - items[i - 1].tick);
    long long medianGap = 0;
    if (!gaps.empty()) {
        std::vector<long long> sorted = gaps;
        std::sort(sorted.begin(), sorted.end());
        medianGap = sorted[sorted.size() / 2];
    }

    std::string joined;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (firstTick && *firstTick < 0) *firstTick = items[i].tick;
        if (lastTick) *lastTick = items[i].tick;
        const std::string& raw = items[i].text;
        std::vector<std::string> segments;
        std::string segment;
        bool trailingBreak = false;
        for (std::size_t p = 0; p < raw.size(); ++p) {
            if (raw[p] == '\n') {
                segments.push_back(segment);
                segment.clear();
                trailingBreak = true;
            } else {
                segment.push_back(raw[p]);
                trailingBreak = false;
            }
        }
        if (!segment.empty() || segments.empty()) segments.push_back(segment);

        for (std::size_t s = 0; s < segments.size(); ++s) {
            const std::string& piece = segments[s];
            std::size_t begin = 0;
            std::size_t last = piece.size();
            while (begin < last && std::isspace(static_cast<unsigned char>(piece[begin]))) ++begin;
            while (last > begin && std::isspace(static_cast<unsigned char>(piece[last - 1]))) --last;
            const bool wordStart = begin > 0;
            const bool wordEnd = last < piece.size();
            bool slash = false;
            std::string syllable;
            bool pendingSpace = false;
            for (std::size_t p = begin; p < last; ++p) {
                const unsigned char c = static_cast<unsigned char>(piece[p]);
                if (c == '/') {
                    slash = true;
                } else if (std::isspace(c)) {
                    pendingSpace = !syllable.empty();
                } else {
                    if (pendingSpace) {
                        syllable.push_back(' ');
                        pendingSpace = false;
                    }
                    syllable.push_back(static_cast<char>(c));
                }
            }
            if (!syllable.empty()) {
                if (s == 0 && i > 0 && medianGap > 0 && !wordStart &&
                    items[i].tick - items[i - 1].tick > 2 * medianGap)
                    joined.push_back(' ');
                if (wordStart && !joined.empty() && joined.back() != ' ' &&
                    joined.back() != '\n') joined.push_back(' ');
                joined += syllable;
                if (wordEnd || slash) joined.push_back(' ');
            }
            if (s + 1 < segments.size() || trailingBreak) joined.push_back('\n');
        }
    }

    std::string collapsed;
    bool pending = false;
    for (unsigned char c : joined) {
        if (c == '\n') {
            collapsed.push_back('\n');
            pending = false;
            continue;
        }
        if (std::isspace(c)) {
            pending = !collapsed.empty();
            continue;
        }
        if (pending) {
            collapsed.push_back(' ');
            pending = false;
        }
        collapsed.push_back(static_cast<char>(c));
    }
    // Rimuove solo i ritorni a capo in eccesso alle estremità.
    while (!collapsed.empty() && collapsed.back() == '\n') collapsed.pop_back();
    while (!collapsed.empty() && collapsed.front() == '\n') collapsed.erase(collapsed.begin());
    return collapsed;
}

std::vector<long long> explicitBoundaries(const ParsedMidi& midi, long long lastTick) {
    std::vector<long long> ticks;
    const long long tolerance = std::max<long long>(1, midi.ticksPerQuarter / 4);
    ticks.push_back(0);
    for (const MidiMetaText& text : midi.texts) {
        if (text.tick <= 0 || text.tick >= lastTick) continue;
        const bool marker = text.type == 6 || text.type == 7 ||
                            ((text.type == 1 || text.type == 5) && looksLikeSection(text.text));
        if (!marker) continue;
        if (std::none_of(ticks.begin(), ticks.end(), [&](long long value) {
                return std::llabs(value - text.tick) <= tolerance;
            }))
            ticks.push_back(text.tick);
    }
    std::sort(ticks.begin(), ticks.end());
    if (ticks.empty() || ticks.back() < lastTick - tolerance) ticks.push_back(lastTick);
    else ticks.back() = lastTick;
    return ticks;
}

std::vector<long long> heuristicBoundaries(const ParsedMidi& midi, long long lastTick) {
    const long long bar = std::max<long long>(1, midi.ticksPerQuarter * 4);
    // I brani brevi hanno meno di 8 battute: in quel caso la finestra di
    // osservazione si riduce, altrimenti non verrebbe trovata alcuna sezione.
    const long long totalBars = std::max<long long>(1, lastTick / bar);
    const long long stepBars = std::max<long long>(1, std::min<long long>(8, totalBars / 2));
    const long long step = bar * stepBars;
    std::vector<std::pair<int, long long>> candidates;
    for (long long tick = step; tick < lastTick - bar / 2; tick += step) {
        const std::set<int> before = pitchClasses(midi, tick - bar * 2, tick);
        const std::set<int> after = pitchClasses(midi, tick, tick + bar * 2);
        int score = 0;
        if (before != after) score += 2;
        const int notesBefore = static_cast<int>(std::count_if(
            midi.notes.begin(), midi.notes.end(),
            [&](const MidiNote& n) { return noteOverlaps(n, tick - bar * 2, tick); }));
        const int notesAfter = static_cast<int>(std::count_if(
            midi.notes.begin(), midi.notes.end(),
            [&](const MidiNote& n) { return noteOverlaps(n, tick, tick + bar * 2); }));
        if (std::abs(notesBefore - notesAfter) > 2) score += 2;
        const bool programChange = std::any_of(
            midi.programs.begin(), midi.programs.end(), [&](const MidiProgramChange& p) {
                return p.tick >= tick - bar && p.tick <= tick + bar;
            });
        if (programChange) score += 3;
        const bool gap = std::none_of(midi.notes.begin(), midi.notes.end(),
                                      [&](const MidiNote& n) {
                                          return n.startTick < tick && n.endTick > tick;
                                      });
        if (gap) score += 1;
        if (score >= 3) candidates.push_back({score, tick});
    }
    if (candidates.empty()) {
        for (long long tick = step; tick < lastTick - bar / 2; tick += step)
            candidates.push_back({1, tick});
    }
    std::sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) {
        if (a.first != b.first) return a.first > b.first;
        return a.second < b.second;
    });
    std::vector<long long> chosen;
    for (const auto& candidate : candidates) {
        if (chosen.size() >= 12) break;
        const long long minGap = bar * std::max<long long>(1, stepBars / 2);
        if (std::all_of(chosen.begin(), chosen.end(), [&](long long value) {
                return std::llabs(value - candidate.second) >= minGap;
            }))
            chosen.push_back(candidate.second);
    }
    std::vector<long long> ticks{0};
    ticks.insert(ticks.end(), chosen.begin(), chosen.end());
    ticks.push_back(lastTick);
    std::sort(ticks.begin(), ticks.end());
    ticks.erase(std::unique(ticks.begin(), ticks.end()), ticks.end());
    return ticks;
}

std::vector<MidiSectionInfo> buildSections(const ParsedMidi& midi, int maxScenes) {
    const long long lastTick = std::max<long long>(1, midi.lastTick);
    std::vector<long long> boundaries = explicitBoundaries(midi, lastTick);
    const bool hasExplicit = boundaries.size() > 2;
    if (!hasExplicit) boundaries = heuristicBoundaries(midi, lastTick);

    std::vector<MidiSectionInfo> sections;
    for (std::size_t i = 0; i + 1 < boundaries.size(); ++i) {
        MidiSectionInfo section;
        section.startTick = boundaries[i];
        section.endTick = std::max(boundaries[i] + 1, boundaries[i + 1]);
        std::string label;
        if (hasExplicit) {
            for (const MidiMetaText& text : midi.texts) {
                if (text.tick == boundaries[i] &&
                    (text.type == 6 || text.type == 7 || looksLikeSection(text.text))) {
                    label = text.text;
                    break;
                }
            }
        }
        section.name = classifySection(label, static_cast<int>(i + 1));
        sections.push_back(section);
    }
    if (sections.empty()) {
        MidiSectionInfo whole;
        whole.name = "Brano intero";
        whole.endTick = lastTick;
        sections.push_back(whole);
    }

    // La fusione è sempre tra sezioni adiacenti: si sacrificano prima quelle
    // brevi e con etichetta equivalente, preservando l'ordine del brano.
    while (static_cast<int>(sections.size()) > maxScenes) {
        std::size_t best = 0;
        double bestCost = std::numeric_limits<double>::max();
        for (std::size_t i = 0; i + 1 < sections.size(); ++i) {
            const MidiSectionInfo& a = sections[i];
            const MidiSectionInfo& b = sections[i + 1];
            double cost = static_cast<double>(b.endTick - b.startTick) / lastTick;
            if (normalizedName(a.name) == normalizedName(b.name)) cost *= 0.1;
            if (cost < bestCost) {
                bestCost = cost;
                best = i;
            }
        }
        MidiSectionInfo merged = sections[best];
        merged.endTick = sections[best + 1].endTick;
        if (normalizedName(merged.name) != normalizedName(sections[best + 1].name))
            merged.name = capLine(merged.name + " / " + sections[best + 1].name, 80);
        sections[best] = merged;
        sections.erase(sections.begin() + static_cast<std::ptrdiff_t>(best + 1));
    }
    return sections;
}

// Spezza una frase lunga in righe di parole intere. Ogni riga riceve un
// intervallo di tick proporzionale, così gli accordi restano allineati.
std::vector<std::string> splitLyricLines(const std::string& text, std::size_t maxChars) {
    std::vector<std::string> result;
    std::string line;
    std::size_t pos = 0;
    while (pos < text.size()) {
        while (pos < text.size() && std::isspace(static_cast<unsigned char>(text[pos]))) ++pos;
        const std::size_t begin = pos;
        while (pos < text.size() && !std::isspace(static_cast<unsigned char>(text[pos]))) ++pos;
        if (begin == pos) break;
        const std::string word = text.substr(begin, pos - begin);
        if (!line.empty() && line.size() + 1 + word.size() > maxChars) {
            result.push_back(line);
            line.clear();
        }
        if (!line.empty()) line.push_back(' ');
        line += word;
    }
    if (!line.empty()) result.push_back(line);
    return result;
}

void fillSectionDetails(const ParsedMidi& midi, MidiSectionInfo* section) {
    // Nessuna deduplicazione: le frasi ripetute (es. il ritornello) fanno
    // parte della canzone e devono restare tutte nello spartito.
    if (midi.karaoke) {
        long long first = -1;
        long long last = -1;
        const std::string lyrics = karaokeLyrics(midi, section->startTick, section->endTick,
                                                 &first, &last);
        if (!lyrics.empty()) {
            const long long startTick = first >= 0 ? first : section->startTick;
            const long long endTick = std::max(last + 1, startTick + 1);
            std::vector<std::string> lines;
            std::size_t pos = 0;
            while (pos <= lyrics.size()) {
                const std::size_t next = lyrics.find('\n', pos);
                const std::string piece = lyrics.substr(
                    pos, next == std::string::npos ? std::string::npos : next - pos);
                const std::vector<std::string> wrapped = splitLyricLines(piece, 100);
                lines.insert(lines.end(), wrapped.begin(), wrapped.end());
                if (next == std::string::npos) break;
                pos = next + 1;
            }
            const long long span = endTick - startTick;
            const std::size_t count = std::max<std::size_t>(1, lines.size());
            for (std::size_t i = 0; i < lines.size(); ++i) {
                section->texts.push_back(lines[i]);
                section->textStartTicks.push_back(startTick + span * static_cast<long long>(i) /
                                                  static_cast<long long>(count));
                section->textEndTicks.push_back(startTick + span * static_cast<long long>(i + 1) /
                                                static_cast<long long>(count));
            }
        }
    }
    // I prefissi eventualmente presenti nel MIDI non devono finire nello
    // spartito: restano solo le parole della canzone.
    static const std::vector<std::string> prefixes = {"voce:", "traccia:", "testo:", "accordi:"};
    for (const MidiMetaText& text : midi.texts) {
        if (text.tick < section->startTick || text.tick >= section->endTick) continue;
        if (midi.karaoke && isLyricMeta(midi, text)) continue;
        std::string line = sanitize(text.text);
        if (line.empty() || text.type == 3 || text.type == 6 || text.type == 7) continue;
        if (isCopyrightText(line) || looksLikeSection(text.text)) continue;
        if (isChordText(line)) continue;  // gli accordi hanno una riga dedicata
        const std::string lowered = lower(line);
        for (const std::string& prefix : prefixes) {
            if (lowered.compare(0, prefix.size(), prefix) == 0) {
                line = trim(line.substr(prefix.size()));
                break;
            }
        }
        if (line.empty()) continue;
        section->texts.push_back(line);
        section->textStartTicks.push_back(text.tick);
        section->textEndTicks.push_back(text.tick + 1);
    }
    std::vector<long long> chordTicks;
    section->chords = parsedChords(midi, section->startTick, section->endTick, &chordTicks);
    if (section->chords.empty()) {
        const std::string computed = computedChord(midi, section->startTick, section->endTick);
        if (!computed.empty()) {
            section->chords.push_back(computed);
            chordTicks.push_back(-1);  // accordo dedotto: nessun tick esplicito
        }
    }
    // Ogni riga di testo dovrebbe avere un accordo: l'accompagnamento può
    // sostenere lo stesso accordo senza nuovi attacchi, quindi qui lo si
    // recupera anche in corrispondenza delle righe che non ne avevano.
    if (!section->texts.empty() && section->chords.size() < section->texts.size()) {
        std::vector<std::string> chords = section->chords;
        std::vector<long long> ticks = chordTicks;
        for (std::size_t t = 0; t < section->texts.size(); ++t) {
            const long long lineStart = section->textStartTicks[t];
            const long long lineEnd = std::max(lineStart + 1, section->textEndTicks[t]);
            const bool covered = std::any_of(ticks.begin(), ticks.end(), [&](long long tick) {
                return tick >= lineStart && tick < lineEnd;
            });
            if (covered) continue;
            std::string chord = chordAtTick(midi, lineStart);
            if (chord.empty()) chord = computedChord(midi, lineStart, lineEnd);
            if (chord.empty()) continue;
            const auto at = std::lower_bound(ticks.begin(), ticks.end(), lineStart);
            const std::size_t index = static_cast<std::size_t>(at - ticks.begin());
            chords.insert(chords.begin() + static_cast<std::ptrdiff_t>(index), chord);
            ticks.insert(ticks.begin() + static_cast<std::ptrdiff_t>(index), lineStart);
        }
        section->chords = chords;
        chordTicks = ticks;
    }
    section->chordTicks = chordTicks;
}

int lastControl(const ParsedMidi& midi, int channel, int cc, long long startTick,
                long long endTick, int fallback) {
    int result = fallback;
    for (const MidiControlChange& control : midi.controls) {
        if (control.channel == channel && control.cc == cc &&
            control.tick >= startTick && control.tick < endTick)
            result = control.value;
    }
    return result;
}

int lastProgram(const ParsedMidi& midi, int channel, long long startTick, long long endTick,
                int fallback) {
    int result = fallback;
    for (const MidiProgramChange& program : midi.programs) {
        if (program.channel == channel && program.tick >= startTick && program.tick < endTick)
            result = program.program;
    }
    return result;
}

void fillScenes(const ParsedMidi& midi, const std::vector<MidiSectionInfo>& sections,
                MidiImportResult* result) {
    const AppSettings defaults = defaultSettings();
    const Scene base = defaults.registrations.front().scenes.front();

    for (std::size_t i = 0; i < sections.size() && i < result->scenes.size(); ++i) {
        const MidiSectionInfo& section = sections[i];
        Scene scene = base;
        scene.index = static_cast<int>(i) + 1;
        scene.name = section.name;

        std::vector<bool> active(kTracks, false);
        for (const MidiNote& note : midi.notes) {
            if (noteOverlaps(note, section.startTick, section.endTick) &&
                note.channel >= 0 && note.channel < kTracks)
                active[static_cast<std::size_t>(note.channel)] = true;
        }
        for (const MidiProgramChange& program : midi.programs) {
            if (program.tick >= section.startTick && program.tick < section.endTick &&
                program.channel >= 0 && program.channel < kTracks)
                active[static_cast<std::size_t>(program.channel)] = true;
        }
        for (const MidiControlChange& control : midi.controls) {
            if (control.tick >= section.startTick && control.tick < section.endTick &&
                control.channel >= 0 && control.channel < kTracks)
                active[static_cast<std::size_t>(control.channel)] = true;
        }

        for (int channel = 0; channel < kTracks; ++channel) {
            TrackSettings track = base.tracks[static_cast<std::size_t>(channel)];
            track.receiveChannel = channel + 1;
            track.enabled = active[static_cast<std::size_t>(channel)];
            if (track.enabled) {
                track.program = clampInt(
                    lastProgram(midi, channel, section.startTick, section.endTick, 0) + 1, 1, 128);
                track.bankMSB = clampInt(lastControl(midi, channel, 0, section.startTick,
                                                     section.endTick, track.bankMSB), 0, 127);
                track.bankLSB = clampInt(lastControl(midi, channel, 32, section.startTick,
                                                     section.endTick, track.bankLSB), 0, 127);
                track.volume = clampInt(lastControl(midi, channel, 7, section.startTick,
                                                    section.endTick, track.volume), 0, 127);
                track.pan = clampInt(lastControl(midi, channel, 10, section.startTick,
                                                 section.endTick, 64) - 64, -63, 63);
                track.expression = clampInt(lastControl(midi, channel, 11, section.startTick,
                                                        section.endTick, track.expression), 0, 127);
                track.reverbSend = clampInt(lastControl(midi, channel, 91, section.startTick,
                                                        section.endTick, track.reverbSend), 0, 127);
                track.chorusSend = clampInt(lastControl(midi, channel, 93, section.startTick,
                                                        section.endTick, track.chorusSend), 0, 127);
            }
            scene.tracks[static_cast<std::size_t>(channel)] = track;
        }
        result->scenes[static_cast<std::size_t>(i)] = scene;
    }

    const int count = static_cast<int>(sections.size());
    for (int i = count; i < kScenes; ++i) {
        Scene unused = base;
        unused.index = i + 1;
        unused.name = "Scena " + std::to_string(i + 1) + " (non usata)";
        for (int channel = 0; channel < kTracks; ++channel)
            unused.tracks[static_cast<std::size_t>(channel)].enabled = false;
        result->scenes[static_cast<std::size_t>(i)] = unused;
    }
    result->sceneCount = count;
}

std::vector<std::size_t> wordStarts(const std::string& text) {
    std::vector<std::size_t> result;
    bool inWord = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const bool space = std::isspace(static_cast<unsigned char>(text[i])) != 0;
        if (!space && !inWord) {
            result.push_back(i);
            inWord = true;
        } else if (space) {
            inWord = false;
        }
    }
    return result;
}

// Costruisce la riga degli accordi con gli spazi necessari per allinearli alle
// parole del testo. I tick dei meta event danno la posizione musicale; quando
// mancano (accordi dedotti dalle note) gli accordi vengono distribuiti.
std::string alignedChordLine(const std::string& lyrics,
                             const std::vector<std::string>& chords,
                             const std::vector<long long>& ticks,
                             long long lineStart, long long lineEnd) {
    if (chords.empty()) return std::string();
    const std::vector<std::size_t> starts = wordStarts(lyrics);
    std::string line;
    std::size_t previousEnd = 0;
    for (std::size_t i = 0; i < chords.size(); ++i) {
        std::size_t column = previousEnd == 0 ? 0 : previousEnd + 1;
        if (!starts.empty()) {
            const long long tick = i < ticks.size() ? ticks[i] : -1;
            if (tick >= 0 && lineEnd > lineStart) {
                const double ratio = std::max(0.0, std::min(1.0,
                    static_cast<double>(tick - lineStart) /
                    static_cast<double>(lineEnd - lineStart)));
                const std::size_t target = static_cast<std::size_t>(
                    ratio * (lyrics.empty() ? 0.0 : static_cast<double>(lyrics.size() - 1)));
                column = starts.front();
                for (std::size_t start : starts) {
                    if (std::llabs(static_cast<long long>(start) -
                                   static_cast<long long>(target)) <
                        std::llabs(static_cast<long long>(column) -
                                   static_cast<long long>(target)))
                        column = start;
                }
            } else {
                const std::size_t index = std::min(
                    starts.size() - 1,
                    i * starts.size() / std::max<std::size_t>(1, chords.size()));
                column = starts[index];
            }
            if (i > 0) column = std::max(column, previousEnd + 1);
            bool snapped = false;
            for (std::size_t start : starts) {
                if (start >= column) {
                    column = start;
                    snapped = true;
                    break;
                }
            }
            if (!snapped) column = std::max(column, previousEnd + 1);
        }
        if (line.size() < column) line.append(column - line.size(), ' ');
        line += chords[i];
        previousEnd = line.size();
    }
    while (!line.empty() && line.back() == ' ') line.pop_back();
    return line;
}

// Il TXT generato contiene solo testi e accordi della canzone: nessuna
// intestazione di sezione, analisi, programma o riga vuota di riempimento.
// Gli accordi sono allineati sopra le parole a cui si riferiscono.
void buildScore(const std::vector<MidiSectionInfo>& sections, MidiImportResult* result) {
    std::string score;
    // Nessuna troncatura: l'eventuale a capo è competenza del visualizzatore.
    const auto add = [&](const std::string& value) {
        const std::string line = sanitize(value);
        if (!line.empty()) score += line + "\n";
    };
    const auto lineStart = [](const MidiSectionInfo& section, std::size_t index) {
        return index < section.textStartTicks.size() ? section.textStartTicks[index]
                                                     : section.startTick;
    };
    const auto lineEnd = [&](const MidiSectionInfo& section, std::size_t index) {
        const long long start = lineStart(section, index);
        return std::max(start + 1, index < section.textEndTicks.size()
                                      ? section.textEndTicks[index]
                                      : section.endTick);
    };

    for (const MidiSectionInfo& section : sections) {
        if (section.texts.empty()) {
            for (const std::string& chord : section.chords) add(chord);
            continue;
        }

        const std::size_t lyricCount = section.texts.size();
        std::vector<std::vector<std::string>> chordsForLine(lyricCount);
        std::vector<std::vector<long long>> ticksForLine(lyricCount);
        const bool timed = std::any_of(section.chordTicks.begin(), section.chordTicks.end(),
                                       [](long long tick) { return tick >= 0; });
        for (std::size_t i = 0; i < section.chords.size(); ++i) {
            std::size_t index = 0;
            if (timed && i < section.chordTicks.size() && section.chordTicks[i] >= 0) {
                const long long tick = section.chordTicks[i];
                index = lyricCount - 1;
                for (std::size_t t = 0; t < lyricCount; ++t) {
                    const long long start = lineStart(section, t);
                    if (tick < start || tick < lineEnd(section, t)) {
                        index = t;
                        break;
                    }
                }
            } else {
                index = std::min(lyricCount - 1,
                                 i * lyricCount / std::max<std::size_t>(1, section.chords.size()));
            }
            chordsForLine[index].push_back(section.chords[i]);
            ticksForLine[index].push_back(i < section.chordTicks.size() ? section.chordTicks[i] : -1);
        }

        for (std::size_t t = 0; t < lyricCount; ++t) {
            const std::string lyric = sanitize(section.texts[t]);
            if (!chordsForLine[t].empty()) {
                add(alignedChordLine(lyric, chordsForLine[t], ticksForLine[t],
                                     lineStart(section, t), lineEnd(section, t)));
            }
            add(lyric);
        }
    }
    result->scoreText = score;
}

}  // namespace

bool importMidiFile(const std::string& path, int maxScenes, MidiImportResult* out,
                    std::string* error) {
    if (!out) {
        if (error) *error = "destinazione import MIDI mancante";
        return false;
    }
    ParsedMidi midi;
    if (!parseMidiFile(path, &midi, error)) return false;

    MidiImportResult result;
    result.title = midi.title;
    result.sceneCount = clampInt(maxScenes, 1, kScenes);
    std::vector<MidiSectionInfo> sections = buildSections(midi, result.sceneCount);
    for (MidiSectionInfo& section : sections) fillSectionDetails(midi, &section);
    result.sections = sections;
    fillScenes(midi, sections, &result);
    buildScore(sections, &result);
    *out = result;
    if (error) error->clear();
    return true;
}

bool createRegistrationFromMidi(const std::string& path, int maxScenes, Registration* out,
                                std::string* error) {
    if (!out) {
        if (error) *error = "destinazione registrazione mancante";
        return false;
    }
    MidiImportResult result;
    if (!importMidiFile(path, maxScenes, &result, error)) return false;

    Registration reg;
    reg.id = makeUuid();
    reg.order = 0;
    const QString sourceName = QFileInfo(QString::fromStdString(path)).completeBaseName();
    reg.name = result.title.empty() ? sourceName.toStdString() : result.title;
    if (reg.name.empty()) reg.name = "Brano da MIDI";
    reg.scenes = result.scenes;

    ScoreRef score;
    score.scoreId = makeUuid();
    score.kind = "TXT";
    score.linesPerPage = result.linesPerPage;
    score.charsPerLine = result.charsPerLine;
    const QDir dir(dataDirectory());
    const QString scoreDir = dir.filePath(QStringLiteral("imported/midi/scores"));
    if (!QDir().mkpath(scoreDir)) {
        if (error) *error = "Impossibile creare la cartella degli spartiti generati";
        return false;
    }
    score.path = (scoreDir + QStringLiteral("/") +
                  QString::fromStdString(score.scoreId) + QStringLiteral(".txt")).toStdString();
    score.embeddedPath.clear();  // il .scenepack lo imposta in fase di export
    const QByteArray bytes = QByteArray::fromStdString(result.scoreText);
    score.sha256 = sha256Hex(reinterpret_cast<const std::uint8_t*>(bytes.constData()),
                             static_cast<std::size_t>(bytes.size()));

    QSaveFile file(QString::fromStdString(score.path));
    file.setDirectWriteFallback(true);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        if (error) *error = "Impossibile scrivere lo spartito generato: " + score.path;
        return false;
    }
    reg.score = score;
    *out = reg;
    if (error) error->clear();
    return true;
}

}  // namespace sint
