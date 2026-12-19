// Legends mode (and other DF "markup" texts) translated by the LLM: chronicles,
// biographies, artifact descriptions. Only the page on screen is translated
#pragma once

namespace DFHack {
class color_ostream;
}

namespace trad::legends {

void update(); // simulation thread
void set_enabled(bool on);
bool enabled();
void status(DFHack::color_ostream &out);

} // namespace trad::legends
