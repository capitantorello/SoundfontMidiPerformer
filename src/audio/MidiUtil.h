#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "../core/Types.h"

namespace sint {

struct MidiEvent {
    std::uint8_t status = 0;
    std::uint8_t data1 = 0;
    std::uint8_t data2 = 0;
};

inline bool isChannelMessage(std::uint8_t status) {
    const int high = status & 0xf0;
    return high >= 0x80 && high <= 0xef;
}

inline bool isNoteOn(const MidiEvent& e) {
    return (e.status & 0xf0) == 0x90 && e.data2 > 0;
}

// MIDI spec: Note On con velocity 0 equivale a Note Off.
inline bool isNoteOff(const MidiEvent& e) {
    const int high = e.status & 0xf0;
    return high == 0x80 || (high == 0x90 && e.data2 == 0);
}

// Filtri per traccia sui controlli che non sono note. I messaggi non
// esplicitamente disabilitati (per esempio CC 7, 120, 121, 123) restano
// instradati come prima alle tracce compatibili per canale.
inline bool acceptsControlChange(const TrackSettings& t, int cc) {
    if (cc == 1) return t.receiveModulation;
    if (cc == 64) return t.receiveSustain;
    return true;
}

inline bool acceptsPitchBend(const TrackSettings& t) { return t.receivePitchBend; }

// RtMidi passa i byte grezzi: con il running status il primo byte è data1.
inline MidiEvent decodeMidi(const std::vector<unsigned char>& bytes, std::uint8_t& lastStatus) {
    MidiEvent e;
    if (bytes.empty()) return e;
    const std::uint8_t first = bytes[0];
    if (first < 0x80 && lastStatus >= 0x80) {
        e.status = lastStatus;
        e.data1 = first;
        e.data2 = bytes.size() > 1 ? bytes[1] : 0;
    } else {
        if (isChannelMessage(first)) lastStatus = first;
        e.status = first;
        e.data1 = bytes.size() > 1 ? bytes[1] : 0;
        e.data2 = bytes.size() > 2 ? bytes[2] : 0;
    }
    return e;
}

// Tiene traccia di quali tracce hanno realmente avviato una nota, su quale
// canale MIDI e con quale nota effettivamente inviata al synth, così il Note Off
// raggiunge solo quelle tracce e rilascia esattamente la nota suonata, anche se
// nel frattempo split, canale, stato "enabled" o traspose sono cambiati.
class NoteTracker {
public:
    NoteTracker() {
        for (int track = 0; track < kTracks; ++track) {
            noteToChannel_[track].fill(-1);
            playedNote_[track].fill(-1);
        }
    }

    // `note` è la nota MIDI in ingresso (usata come chiave), `played` è quella
    // inviata al synth dopo il traspose.
    void noteOn(int track, int channel, int note, int played = -1) {
        if (!valid(track, note)) return;
        noteToChannel_[track][note] = channel;
        playedNote_[track][note] = validNote(played) ? played : note;
    }

    // Restituisce true e, se richiesto, la nota da rilasciare sul synth.
    bool noteOff(int track, int channel, int note, int* played = nullptr) {
        if (!valid(track, note)) return false;
        if (noteToChannel_[track][note] != channel) return false;
        if (played) *played = playedNote_[track][note];
        noteToChannel_[track][note] = -1;
        playedNote_[track][note] = -1;
        return true;
    }

    bool has(int track, int channel, int note) const {
        return valid(track, note) && noteToChannel_[track][note] == channel;
    }

    void clearTrack(int track) {
        if (track >= 0 && track < kTracks) {
            noteToChannel_[track].fill(-1);
            playedNote_[track].fill(-1);
        }
    }

    void clearAll() {
        for (int track = 0; track < kTracks; ++track) {
            noteToChannel_[track].fill(-1);
            playedNote_[track].fill(-1);
        }
    }

private:
    static bool validNote(int note) { return note >= 0 && note < 128; }
    static bool valid(int track, int note) {
        return track >= 0 && track < kTracks && validNote(note);
    }

    // -1 = nota non attiva; altrimenti canale MIDI che l'ha avviata.
    std::array<std::array<int, 128>, kTracks> noteToChannel_;
    std::array<std::array<int, 128>, kTracks> playedNote_;
};

struct HeldNote {
    int channel = 0;     // canale MIDI che ha suonato la nota
    int rawNote = 0;     // nota in ingresso (chiave per NoteTracker)
    int playedNote = 0;  // nota effettiva inviata al synth
};

// Hold delle parti "lower" delle tastiere arranger: le note restano sonore
// dopo il Note Off. La prima nota dopo il rilascio sostituisce l'accordo
// precedente; le note successive senza rilascio si aggiungono allo stesso
// accordo. Lo stato è per traccia.
class HoldTracker {
public:
    HoldTracker() { clearAll(); }

    // Registra una nuova nota e restituisce le note del gruppo precedente da
    // rilasciare prima di suonarla (chiamare solo se l'hold è attivo).
    std::vector<HeldNote> noteOn(int track, int channel, int rawNote, int playedNote) {
        std::vector<HeldNote> previous;
        if (!valid(track, rawNote)) return previous;
        if (released_[track] || heldCount_[track] == 0) {
            for (int note = 0; note < 128; ++note) {
                if (heldChannel_[track][note] >= 0)
                    previous.push_back({heldChannel_[track][note], note, heldPlayed_[track][note]});
            }
            clearTrack(track);
        }
        heldChannel_[track][rawNote] = channel;
        heldPlayed_[track][rawNote] = validNote(playedNote) ? playedNote : rawNote;
        ++heldCount_[track];
        released_[track] = false;
        return previous;
    }

    // true = nota trattenuta: il Note Off non deve raggiungere il synth.
    bool noteOff(int track, int channel, int rawNote, int* played = nullptr) {
        if (!valid(track, rawNote)) return false;
        if (heldChannel_[track][rawNote] != channel) return false;
        if (played) *played = heldPlayed_[track][rawNote];
        released_[track] = true;
        return true;
    }

    // Restituisce e dimentica tutte le note trattenute della traccia.
    std::vector<HeldNote> takeHeld(int track) {
        std::vector<HeldNote> result;
        if (track < 0 || track >= kTracks) return result;
        for (int note = 0; note < 128; ++note) {
            if (heldChannel_[track][note] >= 0)
                result.push_back({heldChannel_[track][note], note, heldPlayed_[track][note]});
        }
        clearTrack(track);
        return result;
    }

    void clearTrack(int track) {
        if (!validTrack(track)) return;
        heldChannel_[track].fill(-1);
        heldPlayed_[track].fill(-1);
        heldCount_[track] = 0;
        released_[track] = false;
    }

    void clearAll() {
        for (int track = 0; track < kTracks; ++track) clearTrack(track);
    }

    bool hasHeld(int track) const { return validTrack(track) && heldCount_[track] > 0; }

private:
    static bool validTrack(int track) { return track >= 0 && track < kTracks; }
    static bool validNote(int note) { return note >= 0 && note < 128; }
    static bool valid(int track, int note) { return validTrack(track) && validNote(note); }

    std::array<std::array<int, 128>, kTracks> heldChannel_;
    std::array<std::array<int, 128>, kTracks> heldPlayed_;
    std::array<int, kTracks> heldCount_{};
    std::array<bool, kTracks> released_{};
};

}  // namespace sint
