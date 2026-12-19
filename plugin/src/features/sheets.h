// Figure and item sheets (thoughts, memories, personality, health, physical
// description, skills, kills, item or artifact description), translated by the LLM
#pragma once

namespace DFHack {
class color_ostream;
}

namespace trad::sheets {

void update(); // simulation thread, before the frame's replacements are forgotten
void set_enabled(bool on);
bool enabled();
void status(DFHack::color_ostream &out);

} // namespace trad::sheets
