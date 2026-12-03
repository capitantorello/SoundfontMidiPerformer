#include "ChordTranspose.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>
#include <vector>

namespace sint {
namespace {

struct ParsedChord {
    int root = 0;
    bool flat = false;
    std::string suffix;
};

bool validSuffix(const std::string& value) {
    static const char* allowed[] = {"", "m", "min", "minor", "maj", "major", "7",
                                    "m7", "min7", "minor7", "maj7", "dim", "aug",
                                    "sus", "sus4"};
    std::string lower;
    for (unsigned char c : value) lower.push_back(static_cast<char>(std::tolower(c)));
    for (const char* item : allowed)
        if (lower == item) return true;
    return false;
}

bool parseChord(std::string token, ParsedChord* out) {
    if (token.empty() || token.size() > 12) return false;
    while (!token.empty() && std::ispunct(static_cast<unsigned char>(token.back())) &&
           token.back() != '#' && token.back() != 'b')
        token.pop_back();
    if (token.empty()) return false;
    int root = -1;
    switch (std::toupper(static_cast<unsigned char>(token[0]))) {
        case 'C': root = 0; break;
        case 'D': root = 2; break;
        case 'E': root = 4; break;
        case 'F': root = 5; break;
        case 'G': root = 7; break;
        case 'A': root = 9; break;
        case 'B': root = 11; break;
        default: return false;
    }
    std::size_t pos = 1;
    bool flat = false;
    if (pos < token.size() && (token[pos] == '#' || token[pos] == 'b')) {
        flat = token[pos] == 'b';
        root = (root + (flat ? 11 : 1)) % 12;
        ++pos;
    }
    const std::string suffix = token.substr(pos);
    if (!validSuffix(suffix)) return false;
    if (out) *out = {root, flat, suffix};
    return true;
}

std::string chordName(int root, bool flat, const std::string& suffix) {
    static const char* sharps[12] = {"C", "C#", "D", "D#", "E", "F",
                                     "F#", "G", "G#", "A", "A#", "B"};
    static const char* flats[12] = {"C", "Db", "D", "Eb", "E", "F",
                                    "Gb", "G", "Ab", "A", "Bb", "B"};
    const int pc = ((root % 12) + 12) % 12;
    return std::string(flat ? flats[pc] : sharps[pc]) + suffix;
}

std::vector<std::string> splitSlash(const std::string& token) {
    std::vector<std::string> parts;
    std::size_t begin = 0;
    while (true) {
        const std::size_t end = token.find('/', begin);
        parts.push_back(token.substr(begin, end == std::string::npos
                                                  ? std::string::npos
                                                  : end - begin));
        if (end == std::string::npos) break;
        begin = end + 1;
    }
    return parts;
}

std::string transposeToken(const std::string& token, int semitones) {
    const auto parts = splitSlash(token);
    std::string result;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        ParsedChord chord;
        if (!parseChord(parts[i], &chord)) return token;
        if (i > 0) result.push_back('/');
        result += chordName(chord.root + semitones, chord.flat, chord.suffix);
    }
    return result;
}

}  // namespace

bool isChordLine(const std::string& line) {
    if (line.empty()) return false;
    bool found = false;
    std::size_t pos = 0;
    while (pos < line.size()) {
        while (pos < line.size() && std::isspace(static_cast<unsigned char>(line[pos]))) ++pos;
        if (pos >= line.size()) break;
        const std::size_t begin = pos;
        while (pos < line.size() && !std::isspace(static_cast<unsigned char>(line[pos]))) ++pos;
        const std::string token = line.substr(begin, pos - begin);
        if (token == "/") continue;
        for (const auto& part : splitSlash(token)) {
            ParsedChord chord;
            if (!parseChord(part, &chord)) return false;
            found = true;
        }
    }
    return found;
}

std::string transposeChordLine(const std::string& line, int semitones) {
    if (semitones == 0 || !isChordLine(line)) return line;
    std::string result;
    std::size_t pos = 0;
    std::string pending;
    while (pos < line.size()) {
        if (std::isspace(static_cast<unsigned char>(line[pos]))) {
            pending.push_back(line[pos++]);
            continue;
        }
        const std::size_t begin = pos;
        while (pos < line.size() && !std::isspace(static_cast<unsigned char>(line[pos]))) ++pos;
        const std::string token = line.substr(begin, pos - begin);
        result += pending;
        pending.clear();
        result += token == "/" ? token : transposeToken(token, semitones);
    }
    result += pending;
    return result;
}

}  // namespace sint
