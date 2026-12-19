// Label width
//
// DF puts its labels at fixed columns sized for English and doesn't give the room
// available (space = 0, clip = whole screen). So we learn it: for each screen line (and
// each layer), we note where the recently drawn texts start. If a text overflows
// onto the next one, we use its short form (the language's shorts.tsv), otherwise we cut it with
// a period. Overflows are recorded ("overflow save"): that's the list of short forms
// to write
#pragma once

#include <string>

namespace DFHack {
class color_ostream;
}

namespace trad::fit {

void load(DFHack::color_ostream &out);

// Draw thread only. layer: 0 screen, 1 top layer
const std::string *fit_width(int layer, const std::string *t, int just);

void set_enabled(bool on);
bool enabled();
void save_overflows(DFHack::color_ostream &out, const std::string &path);
void status(DFHack::color_ostream &out);

} // namespace trad::fit
