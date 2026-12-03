#include "KaraokeTimeline.h"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cstddef>
#include <vector>

namespace sint {
namespace {

bool isLyricText(const ParsedMidi& midi, const MidiMetaText& text) {
    if (text.text.empty()) return false;
    if (text.type == 5) return true;
    return midi.karaoke && isKaraokeLyricText(text);
}

std::string normalizeSyllable(const std::string& raw, bool* wordEnd, bool* wordStart) {
    std::string value;
    bool slash = false;
    for (unsigned char c : raw) {
        if (c == '\r' || c == '\n' || c == '\t') value.push_back(' ');
        else if (c == '/' || c == '\\') slash = true;
        else value.push_back(static_cast<char>(c));
    }
    std::size_t begin = 0;
    std::size_t last = value.size();
    while (begin < last && std::isspace(static_cast<unsigned char>(value[begin]))) ++begin;
    while (last > begin && std::isspace(static_cast<unsigned char>(value[last - 1]))) --last;
    *wordStart = begin > 0;
    *wordEnd = slash || last < value.size();

    std::string result;
    bool pending = false;
    for (std::size_t i = begin; i < last; ++i) {
        const unsigned char c = static_cast<unsigned char>(value[i]);
        if (std::isspace(c)) pending = !result.empty();
        else {
            if (pending) result.push_back(' ');
            result.push_back(static_cast<char>(c));
            pending = false;
        }
    }
    return result;
}

int microsPerQuarterAt(const std::vector<MidiTempoChange>& tempos, long long tick) {
    int micros = 500000;
    for (const auto& change : tempos) {
        if (change.tick > tick) break;
        micros = change.microsPerQuarter;
    }
    return std::max(1, micros);
}

int ticksPerBeat(const std::vector<MidiTimeSignature>& sigs, long long tick, int tpq) {
    int denominator = 4;
    for (const auto& sig : sigs) {
        if (sig.tick > tick) break;
        denominator = sig.denominator;
    }
    return std::max(1, tpq * 4 / std::max(1, denominator));
}

void computeBarBeatAt(const std::vector<MidiTimeSignature>& sigs, long long tick, int tpq,
                      int* bar, int* beat) {
    int numerator = 4;
    int denominator = 4;
    long long pos = 0;
    long long resultBar = 1;
    for (const auto& sig : sigs) {
        if (sig.tick > tick) break;
        const long long tpb = ticksPerBeat(sigs, sig.tick - 1, tpq);
        const long long barLength = std::max<long long>(1, tpb * numerator);
        if (sig.tick > pos) {
            resultBar += std::max<long long>(1, (sig.tick - pos) / barLength);
            pos = sig.tick;
        }
        numerator = sig.numerator;
        denominator = sig.denominator;
    }
    const long long tpb = std::max(1, tpq * 4 / std::max(1, denominator));
    const long long barLength = std::max<long long>(1, tpb * std::max(1, numerator));
    resultBar += std::max<long long>(0, (tick - pos) / barLength);
    long long within = (tick - pos) % barLength;
    if (within < 0) within = 0;
    *bar = static_cast<int>(resultBar);
    *beat = static_cast<int>(within / tpb) + 1;
    if (*beat > numerator) *beat = std::max(1, numerator);
}

long long computeTickForBarBeat(const std::vector<MidiTimeSignature>& sigs, int targetBar,
                                int targetBeat, int tpq) {
    targetBar = std::max(1, targetBar);
    int numerator = 4;
    int denominator = 4;
    long long pos = 0;
    long long bar = 1;
    for (const auto& sig : sigs) {
        const long long tpb = std::max(1, tpq * 4 / std::max(1, denominator));
        const long long barLength = std::max<long long>(1, tpb * std::max(1, numerator));
        const long long bars = sig.tick > pos ? (sig.tick - pos) / barLength : 0;
        if (targetBar < bar + bars) {
            const int beat = std::clamp(targetBeat, 1, std::max(1, numerator));
            return pos + (targetBar - bar) * barLength + (beat - 1) * tpb;
        }
        bar += bars;
        pos = sig.tick;
        numerator = sig.numerator;
        denominator = sig.denominator;
    }
    const long long tpb = std::max(1, tpq * 4 / std::max(1, denominator));
    const long long barLength = std::max<long long>(1, tpb * std::max(1, numerator));
    const int beat = std::clamp(targetBeat, 1, std::max(1, numerator));
    return pos + (targetBar - bar) * barLength + (beat - 1) * tpb;
}

}  // namespace

bool KaraokeTimeline::load(const ParsedMidi& midi) {
    clear();
    tempos_ = midi.tempos;
    timeSignatures_ = midi.timeSignatures;
    ticksPerQuarter_ = std::max(1, midi.ticksPerQuarter);
    lastTick_ = std::max<long long>(1, midi.lastTick);

    events_.reserve(midi.notes.size() * 2 + midi.programs.size() + midi.controls.size());
    for (const auto& note : midi.notes) {
        events_.push_back({note.startTick, 0, note.channel, note.note,
                           std::max(1, note.velocity)});
        events_.push_back({std::max(note.startTick + 1, note.endTick), 1,
                           note.channel, note.note, 0});
    }
    for (const auto& change : midi.programs)
        events_.push_back({change.tick, 3, change.channel, change.program, 0});
    for (const auto& change : midi.controls)
        events_.push_back({change.tick, 2, change.channel, change.cc, change.value});
    const auto priority = [](int kind) { return kind == 1 ? 0 : kind == 0 ? 1 : 2; };
    std::stable_sort(events_.begin(), events_.end(), [&](const KaraokeEvent& a,
                                                         const KaraokeEvent& b) {
        if (a.tick != b.tick) return a.tick < b.tick;
        return priority(a.kind) < priority(b.kind);
    });

    struct Source {
        long long tick = 0;
        std::string text;
        bool wordStart = false;
        bool wordEnd = false;
    };
    std::vector<Source> syllables;
    for (const auto& text : midi.texts) {
        if (!isLyricText(midi, text)) continue;
        Source source;
        source.tick = text.tick;
        source.text = normalizeSyllable(text.text, &source.wordEnd, &source.wordStart);
        if (!source.text.empty()) syllables.push_back(source);
    }
    std::sort(syllables.begin(), syllables.end(),
              [](const Source& a, const Source& b) { return a.tick < b.tick; });

    long long medianGap = 0;
    if (syllables.size() > 1) {
        std::vector<long long> gaps;
        for (std::size_t i = 1; i < syllables.size(); ++i)
            gaps.push_back(syllables[i].tick - syllables[i - 1].tick);
        std::sort(gaps.begin(), gaps.end());
        medianGap = gaps[gaps.size() / 2];
    }

    KaraokeLine line;
    std::size_t lineLength = 0;
    const auto pushLine = [&]() {
        if (line.syllables.empty()) return;
        lines_.push_back(line);
        line = KaraokeLine();
        lineLength = 0;
    };
    for (std::size_t i = 0; i < syllables.size(); ++i) {
        const Source& source = syllables[i];
        const long long end = i + 1 < syllables.size()
                                  ? syllables[i + 1].tick
                                  : source.tick + std::max<long long>(1, ticksPerQuarter_ / 2);
        const long long gap = line.syllables.empty()
                                  ? 0
                                  : source.tick - line.syllables.back().startTick;
        if (!line.syllables.empty() &&
            ((source.wordEnd && lineLength + source.text.size() > 70) ||
             (medianGap > 0 && gap > 4 * medianGap)))
            pushLine();
        if (line.syllables.empty()) line.startTick = source.tick;
        line.endTick = end;
        // Spazi iniziali/finali nel meta-event (o '/', '\') segnano confini
        // parola: vanno conservati, altrimenti il testo karaoke si attacca.
        const bool prevEndsWithSpace =
            !line.syllables.empty() && !line.syllables.back().text.empty() &&
            line.syllables.back().text.back() == ' ';
        const bool wordBreak = source.wordEnd || (medianGap > 0 && gap > 3 * medianGap);
        std::string syllableText = source.text;
        if (source.wordStart && !line.syllables.empty() && !prevEndsWithSpace)
            syllableText.insert(syllableText.begin(), ' ');
        if (wordBreak && !syllableText.empty() && syllableText.back() != ' ')
            syllableText.push_back(' ');
        line.syllables.push_back({syllableText, source.tick, end});
        lineLength += source.text.size() + 1;
    }
    pushLine();
    return !events_.empty();
}

void KaraokeTimeline::clear() {
    events_.clear();
    lines_.clear();
    tempos_.clear();
    timeSignatures_.clear();
    lastTick_ = 0;
    ticksPerQuarter_ = 480;
}

double KaraokeTimeline::secondsPerTickAt(long long tick) const {
    return static_cast<double>(microsPerQuarterAt(tempos_, tick)) / 1000000.0 /
           std::max(1, ticksPerQuarter_);
}

long long KaraokeTimeline::advanceTicks(long long fromTick, double seconds, double speed) const {
    if (seconds <= 0 || speed <= 0) return fromTick;
    double position = static_cast<double>(fromTick);
    double remaining = seconds * speed;
    int guard = 0;
    while (remaining > 1e-12 && guard++ < 128) {
        const double secondsPerTick = secondsPerTickAt(static_cast<long long>(position));
        long long nextTempo = LLONG_MAX;
        for (const auto& change : tempos_)
            if (change.tick > static_cast<long long>(position)) {
                nextTempo = change.tick;
                break;
            }
        if (nextTempo == LLONG_MAX) {
            position += remaining / secondsPerTick;
            remaining = 0;
        } else {
            const double until = (static_cast<double>(nextTempo) - position) * secondsPerTick;
            if (until <= remaining) {
                position = static_cast<double>(nextTempo);
                remaining -= until;
            } else {
                position += remaining / secondsPerTick;
                remaining = 0;
            }
        }
    }
    return std::min(lastTick_, static_cast<long long>(position));
}

void KaraokeTimeline::barBeatAt(long long tick, int* bar, int* beat) const {
    computeBarBeatAt(timeSignatures_, tick, ticksPerQuarter_, bar, beat);
}

long long KaraokeTimeline::tickForBarBeat(int bar, int beat) const {
    return computeTickForBarBeat(timeSignatures_, bar, beat, ticksPerQuarter_);
}

int KaraokeTimeline::tempoBpmAt(long long tick) const {
    return 60000000 / microsPerQuarterAt(tempos_, tick);
}

}  // namespace sint
