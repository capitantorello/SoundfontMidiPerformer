#pragma once

#include <QString>
#include <QStringList>

namespace sint {

// Nomi GM standard per i programmi 1..128.
QString gmProgramName(int program);
QStringList gmProgramNames();

// Nome nota in notazione scientifica: 60 -> "C4", 0 -> "C-1", 127 -> "G9".
QString midiNoteName(int note);

// Etichetta compatta dell'intervallo di una traccia, es. "C3–C6" o "TUTTO".
QString splitRangeLabel(int left, int right);

}  // namespace sint
