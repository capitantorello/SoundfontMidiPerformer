// Regressioni sul percorso dei messaggi MIDI in ingresso.
#include "audio/MidiUtil.h"

#include <cstdint>
#include <iostream>

using namespace sint;

namespace {

int failures = 0;

void check(bool condition, const char* message) {
    if (!condition) {
        ++failures;
        std::cerr << "FALLITO: " << message << '\n';
    }
}

void testNoteClassification() {
    const MidiEvent noteOnMsg{0x91, 60, 100};
    const MidiEvent noteOffMsg{0x81, 60, 0};
    const MidiEvent zeroVelocity{0x91, 60, 0};
    const MidiEvent cc{0xb0, 120, 0};

    check(isNoteOn(noteOnMsg) && !isNoteOff(noteOnMsg), "Note On normale");
    check(isNoteOff(noteOffMsg) && !isNoteOn(noteOffMsg), "Note Off dedicato");
    check(isNoteOff(zeroVelocity) && !isNoteOn(zeroVelocity),
          "Note On con velocity 0 deve essere un Note Off");
    check(!isNoteOn(cc) && !isNoteOff(cc), "CC non è una nota");
    check(isChannelMessage(0x91) && !isChannelMessage(0xf8),
          "messaggi di canale vs system realtime");
}

void testRunningStatus() {
    std::uint8_t last = 0;
    const MidiEvent first = decodeMidi({0x91, 60, 100}, last);
    check(first.status == 0x91 && first.data1 == 60 && first.data2 == 100,
          "primo Note On con status esplicito");
    check(last == 0x91, "status memorizzato");

    // Dopo un Note On, un messaggio che inizia con un dato usa il running status.
    const MidiEvent second = decodeMidi({62, 0}, last);
    check(second.status == 0x91 && second.data1 == 62 && second.data2 == 0,
          "Note Off via running status (velocity 0)");

    const MidiEvent realtime = decodeMidi({0xf8}, last);
    check(realtime.status == 0xf8 && last == 0x91,
          "system realtime non deve sovrascrivere il running status");

    const MidiEvent third = decodeMidi({64, 127}, last);
    check(third.status == 0x91 && third.data1 == 64 && third.data2 == 127,
          "running status dopo byte realtime");
}

void testNoteTracker() {
    NoteTracker tracker;
    tracker.noteOn(0, 0, 60);   // traccia 0, canale MIDI 1
    tracker.noteOn(1, 0, 60);   // traccia 1, stesso canale (layer)
    tracker.noteOn(2, 1, 60);   // traccia 2, canale MIDI 2

    check(tracker.has(0, 0, 60) && tracker.has(1, 0, 60) && tracker.has(2, 1, 60),
          "note attive sulle tracce corrette");
    check(!tracker.noteOff(0, 1, 60), "Note Off su canale diverso non rilascia");
    check(tracker.noteOff(0, 0, 60), "Note Off sul canale giusto rilascia");
    check(!tracker.has(0, 0, 60), "traccia 0 rilasciata");
    check(tracker.has(1, 0, 60) && tracker.has(2, 1, 60),
          "le altre tracce restano attive");

    tracker.clearTrack(1);
    check(!tracker.has(1, 0, 60) && tracker.has(2, 1, 60), "clearTrack mirato");
    tracker.clearAll();
    check(!tracker.has(2, 1, 60), "clearAll");
}

void testTransposedNoteOff() {
    NoteTracker tracker;
    tracker.noteOn(0, 2, 60, 48);   // nota 60 suonata, nota 48 inviata al synth
    int played = -1;
    check(tracker.has(0, 2, 60), "nota trasposta attiva con la nota grezza");
    check(tracker.noteOff(0, 2, 60, &played) && played == 48,
          "Note Off rilascia la nota effettivamente suonata");
    check(!tracker.noteOff(0, 2, 60), "secondo Note Off non rilascia nulla");
}

void testControlFilters() {
    TrackSettings t;
    check(acceptsControlChange(t, 1) && acceptsControlChange(t, 64) &&
              acceptsControlChange(t, 7) && acceptsPitchBend(t),
          "controlli abilitati di default");

    t.receiveModulation = false;
    check(!acceptsControlChange(t, 1), "CC1 disabilitato");
    check(acceptsControlChange(t, 64) && acceptsControlChange(t, 7),
          "disabilitare CC1 non blocca gli altri CC");

    t.receiveSustain = false;
    check(!acceptsControlChange(t, 64), "CC64 disabilitato");
    check(acceptsControlChange(t, 121), "reset controller non è filtrato");

    t.receivePitchBend = false;
    check(!acceptsPitchBend(t), "pitch bend disabilitato");
}

void testHoldTracker() {
    HoldTracker hold;
    check(!hold.hasHeld(0), "hold disattivato all'inizio");

    // Un accordo di tre note resta trattenuto dopo i Note Off.
    check(hold.noteOn(0, 0, 60, 48).empty(), "prima nota non rilascia nulla");
    hold.noteOn(0, 0, 64, 52);
    hold.noteOn(0, 0, 67, 55);
    check(hold.hasHeld(0), "accordo trattenuto");
    int played = -1;
    check(hold.noteOff(0, 0, 60, &played) && played == 48,
          "Note Off trattenuto restituisce la nota suonata");
    check(hold.noteOff(0, 0, 64) && hold.noteOff(0, 0, 67), "tutte le note trattenute");
    check(hold.hasHeld(0), "l'accordo resta attivo dopo il rilascio");
    check(hold.noteOff(0, 0, 60), "Note Off ripetuto resta trattenuto");

    // Il nuovo accordo sostituisce quello vecchio: vengono restituite le tre
    // note da rilasciare prima di suonare la prima nota del nuovo accordo.
    const auto old = hold.noteOn(0, 0, 60, 60);
    check(old.size() == 3, "nuovo accordo rilascia tre note vecchie");
    check(old[0].rawNote == 60 && old[0].playedNote == 48 &&
              old[1].rawNote == 64 && old[2].rawNote == 67,
          "note vecchie restituite con nota grezza e suonata");
    hold.noteOn(0, 0, 64, 64);
    check(hold.takeHeld(0).size() == 2, "takeHeld restituisce il nuovo accordo");
    check(!hold.hasHeld(0), "takeHeld svuota la traccia");

    // Le tracce sono indipendenti e il canale fa da chiave.
    hold.noteOn(0, 1, 60, 60);
    hold.noteOn(1, 1, 60, 60);
    check(!hold.noteOff(0, 0, 60), "canale diverso non rilascia l'hold");
    check(hold.noteOff(0, 1, 60), "canale corretto rilascia l'hold");
    check(hold.hasHeld(1), "altra traccia non è stata toccata");
    hold.clearTrack(1);
    check(!hold.hasHeld(1), "clearTrack mirato");
    hold.clearAll();
    check(!hold.hasHeld(0), "clearAll");
}

}  // namespace

int main() {
    testNoteClassification();
    testRunningStatus();
    testNoteTracker();
    testTransposedNoteOff();
    testControlFilters();
    testHoldTracker();
    if (failures == 0) std::cout << "Tutti i test MIDI sono passati.\n";
    return failures == 0 ? 0 : 1;
}
