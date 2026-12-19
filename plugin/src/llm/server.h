// Local LLM server (llama.cpp's llama-server, OpenAI compatible API): startup, requests
#pragma once

#include <string>

namespace DFHack {
class color_ostream;
}

namespace trad::llm::server {

constexpr int kPort = 8089;
constexpr int kParallel = 4; // simultaneous requests (-np of llama-server)

// Starts llama-server if it doesn't answer already (tied to DF: it stops with it)
bool start(DFHack::color_ostream &out);
void stop(); // only if the plugin started it
bool healthy();

// A chat answer (UTF-8), false on failure
bool chat(const std::string &system, const std::string &user, int max_tokens, std::string &answer);

} // namespace trad::llm::server
