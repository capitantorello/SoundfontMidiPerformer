#pragma once

#include <string>

namespace sint {

bool isChordLine(const std::string& line);
std::string transposeChordLine(const std::string& line, int semitones);

}  // namespace sint
