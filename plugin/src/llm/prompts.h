// Instructions given to the model, per language: the language's prompts.txt file
// (UTF-8), in "[name]" sections followed by their text
//
//  [system]        general instructions (announcements)
//  [glossary]      label before the sentence glossary
//  [female] [male] sex hint glued after a figure
//  [job] [reason]  pieces of a job cancellation (the text follows the instruction)
//  [cancel]        rebuilt sentence: {who}, {job}, {reason}
//  [sheet] [sheet_female] [sheet_male]  figure and item sheets
//  [legends]       Legends mode paragraphs
#pragma once

#include <string>

namespace trad::llm::prompts {

bool load(const std::string &path, std::string &err);
const std::string &get(const std::string &name); // empty if missing

} // namespace trad::llm::prompts
