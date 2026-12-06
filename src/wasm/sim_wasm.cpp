#include "sim/Interpreter.h"
#include "Frontend.h"

#include <cstdio>
#include <string>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#define ALGO_EXPORT EMSCRIPTEN_KEEPALIVE
#else
#define ALGO_EXPORT
#endif

namespace {

void appendJsonString(std::string& out, const std::string& s) {
    out.push_back('"');
    for (unsigned char ch : s) {
        switch (ch) {
        case '"':  out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (ch < 0x20) {
                char buf[7];
                std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(ch));
                out += buf;
            } else {
                out.push_back(static_cast<char>(ch));
            }
            break;
        }
    }
    out.push_back('"');
}

} // namespace

extern "C" {

ALGO_EXPORT const char* algo_web_run(const char* source_utf8, const char* stdin_utf8) {
    static std::string resultBuffer;
    std::string src = source_utf8 ? source_utf8 : "";
    std::string inp = stdin_utf8 ? stdin_utf8 : "";

    algo::sim::RunResult res = algo::sim::runSource("programme.algo", src, inp);
    resultBuffer.clear();
    resultBuffer += "{\"exitCode\":";
    resultBuffer += std::to_string(res.exitCode);
    resultBuffer += ",\"stdout\":";
    appendJsonString(resultBuffer, res.stdoutText);
    resultBuffer += ",\"stderr\":";
    appendJsonString(resultBuffer, res.stderrText);
    resultBuffer += ",\"steps\":";
    resultBuffer += std::to_string(res.stepsExecuted);
    resultBuffer += "}";
    return resultBuffer.c_str();
}

ALGO_EXPORT const char* algo_web_check(const char* source_utf8) {
    static std::string checkBuffer;
    std::string src = source_utf8 ? source_utf8 : "";
    algo::AnalysisResult analysis = algo::analyzeSource("programme.algo", src, false);

    checkBuffer.clear();
    checkBuffer += "{\"ok\":";
    checkBuffer += (analysis.ok ? "true" : "false");
    checkBuffer += ",\"diagnostics\":[";
    for (size_t i = 0; i < analysis.diagnostics.size(); ++i) {
        if (i > 0) checkBuffer.push_back(',');
        const auto& d = analysis.diagnostics[i];
        checkBuffer += "{\"line\":";
        checkBuffer += std::to_string(d.loc.line);
        checkBuffer += ",\"col\":";
        checkBuffer += std::to_string(d.loc.col);
        checkBuffer += ",\"message\":";
        appendJsonString(checkBuffer, d.message);
        checkBuffer.push_back('}');
    }
    checkBuffer += "]}";
    return checkBuffer.c_str();
}

} // extern "C"
