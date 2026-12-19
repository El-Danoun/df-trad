#include "server.h"

#include "../paths.h"
#include "../core/charset.h"

#include "ColorText.h"

#include <cstdio>
#include <windows.h>
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")

using DFHack::color_ostream;

namespace trad::llm::server {
namespace {

PROCESS_INFORMATION g_pi{};
HANDLE g_job = nullptr;

std::string json_str(const std::string &utf8) {
    std::string o = "\"";
    for (unsigned char c : utf8) {
        switch (c) {
        case '"': o += "\\\""; break;
        case '\\': o += "\\\\"; break;
        case '\n': o += "\\n"; break;
        case '\r': o += "\\r"; break;
        case '\t': o += "\\t"; break;
        default:
            if (c < 0x20) {
                char b[8];
                snprintf(b, sizeof b, "\\u%04x", c);
                o += b;
            } else {
                o.push_back((char)c);
            }
        }
    }
    return o + "\"";
}

// Value of the first "content" key (string) found after "message"
bool json_content(const std::string &js, std::string &out) {
    size_t p = js.find("\"message\"");
    p = js.find("\"content\"", p == std::string::npos ? 0 : p);
    if (p == std::string::npos || (p = js.find(':', p)) == std::string::npos ||
        (p = js.find('"', p)) == std::string::npos)
        return false;
    out.clear();
    for (++p; p < js.size(); ++p) {
        char c = js[p];
        if (c == '"')
            return true;
        if (c != '\\') {
            out.push_back(c);
            continue;
        }
        if (++p >= js.size())
            return false;
        switch (char e = js[p]) {
        case 'n': out.push_back('\n'); break;
        case 't': out.push_back('\t'); break;
        case 'r': case 'b': case 'f': break;
        case 'u': {
            if (p + 4 >= js.size())
                return false;
            uint32_t c1 = std::stoul(js.substr(p + 1, 4), nullptr, 16);
            p += 4;
            if (c1 >= 0xD800 && c1 < 0xDC00 && p + 6 < js.size() && js[p + 1] == '\\' && js[p + 2] == 'u') {
                uint32_t c2 = std::stoul(js.substr(p + 3, 4), nullptr, 16);
                c1 = 0x10000 + ((c1 - 0xD800) << 10) + (c2 - 0xDC00);
                p += 6;
            }
            charset::put_utf8(out, c1);
            break;
        }
        default: out.push_back(e);
        }
    }
    return false;
}

bool http_call(const wchar_t *verb, const wchar_t *path, const std::string &body, std::string &resp, int timeout_ms) {
    resp.clear();
    HINTERNET ses = WinHttpOpen(L"trad", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses)
        return false;
    WinHttpSetTimeouts(ses, timeout_ms, timeout_ms, timeout_ms, timeout_ms);
    bool ok = false;
    HINTERNET con = WinHttpConnect(ses, L"127.0.0.1", kPort, 0);
    HINTERNET req = con ? WinHttpOpenRequest(con, verb, path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0)
                        : nullptr;
    if (req) {
        const wchar_t *hdr = L"Content-Type: application/json\r\n";
        if (WinHttpSendRequest(req, hdr, (DWORD)-1L, (void *)body.data(), (DWORD)body.size(), (DWORD)body.size(), 0) &&
            WinHttpReceiveResponse(req, nullptr)) {
            DWORD status = 0, len = sizeof status;
            WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                                &status, &len, WINHTTP_NO_HEADER_INDEX);
            DWORD avail = 0;
            while (WinHttpQueryDataAvailable(req, &avail) && avail) {
                std::string chunk(avail, '\0');
                DWORD got = 0;
                if (!WinHttpReadData(req, chunk.data(), avail, &got))
                    break;
                resp.append(chunk.data(), got);
            }
            ok = status == 200;
        }
        WinHttpCloseHandle(req);
    }
    if (con)
        WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    return ok;
}

// First .gguf model of the folder (alphabetical order): you switch models by switching files
std::string find_model(const std::string &dir) {
    std::string best;
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((dir + "/*.gguf").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE)
        return best;
    do {
        std::string n = fd.cFileName;
        if (best.empty() || n < best)
            best = n;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return best;
}

} // namespace

bool healthy() {
    std::string r;
    return http_call(L"GET", L"/health", "", r, 1500) && r.find("ok") != std::string::npos;
}

bool start(color_ostream &out) {
    if (healthy())
        return true; // already running (started by hand or by an earlier session)
    std::string dir = paths::llama_dir();
    std::string model = find_model(dir + "/models");
    if (model.empty()) {
        out.printerr("trad: aucun modèle .gguf dans {}/models\n", dir);
        return false;
    }
    std::string cmd = "\"" + dir + "/bin/llama-server.exe\" -m \"" + dir + "/models/" + model + "\" -ngl 99 -c 8192 -np " +
                      std::to_string(kParallel) + " --host 127.0.0.1 --port " + std::to_string(kPort) + " --log-disable";
    std::wstring wcmd(cmd.begin(), cmd.end());
    STARTUPINFOW si{sizeof si};
    if (!CreateProcessW(nullptr, wcmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr,
                        nullptr, &si, &g_pi)) {
        out.printerr("trad: impossible de lancer llama-server ({})\n", cmd);
        return false;
    }
    g_job = CreateJobObjectW(nullptr, nullptr); // the server stops with DF
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{};
    li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(g_job, JobObjectExtendedLimitInformation, &li, sizeof li);
    AssignProcessToJobObject(g_job, g_pi.hProcess);
    ResumeThread(g_pi.hThread);
    out.print("trad: llama-server lancé ({}), chargement du modèle en arrière-plan\n", model);
    return true;
}

void stop() {
    if (g_pi.hProcess) {
        TerminateProcess(g_pi.hProcess, 0);
        CloseHandle(g_pi.hProcess);
        CloseHandle(g_pi.hThread);
        g_pi = {};
    }
    if (g_job) {
        CloseHandle(g_job);
        g_job = nullptr;
    }
}

bool chat(const std::string &system, const std::string &user, int max_tokens, std::string &answer) {
    std::string body = "{\"messages\":[{\"role\":\"system\",\"content\":" + json_str(system) +
                       "},{\"role\":\"user\",\"content\":" + json_str(user) +
                       "}],\"temperature\":0.1,\"max_tokens\":" + std::to_string(max_tokens) + "}";
    std::string resp;
    return http_call(L"POST", L"/v1/chat/completions", body, resp, 60000) && json_content(resp, answer);
}

} // namespace trad::llm::server
