// Announcements (log, notifications, tooltips): the text of each new announcement is
// fixed (rules, world names), then translated by the LLM if it's on
#pragma once

namespace trad::reports {

// Simulation thread, every frame, core locked: df::report::text can be changed
void update();

// The latest announcements already there are picked up again (game load, LLM started): they
// show up in the notifications and the log
void rescan();

} // namespace trad::reports
