// Where the plugin files live
//
// Installed (package): everything is under hack/trad/ in the DF folder, one subfolder per
// language (hack/trad/fr/dict.tsv...). In dev: the data built by the
// tools/ scripts (build/data/<lang>/), the Lua scripts and the traces of the repo
#pragma once

#include <string>

namespace trad::paths {

bool installed();

// Active language (folder code: "fr"). Read from hack/trad/language.txt, "fr" otherwise
const std::string &language();
void set_language(const std::string &code);

std::string data(const std::string &name);  // data file of the active language
std::string lua(const std::string &name);   // plugin Lua script
std::string trace(const std::string &name); // debug file
std::string llama_dir();                    // llama.cpp (server and models)

} // namespace trad::paths
