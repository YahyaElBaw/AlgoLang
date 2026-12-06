#include "lsp/Server.h"
#include "lsp/Analysis.h"

#include <cctype>
#include <cstdlib>
#include <iostream>
#include <nlohmann/json.hpp>
#include <string>
#include <unordered_map>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace algo::lsp {

using json = nlohmann::json;

namespace {

bool equalsIgnoreCaseAscii(const std::string& a, const char* b) {
    size_t i = 0;
    for (; b[i] && i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return b[i] == '\0' && i == a.size();
}

bool readLspMessage(std::istream& in, std::string& outBody) {
    size_t contentLength = 0;
    bool gotHeader = false;
    std::string line;

    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) {
            if (gotHeader) break;
            continue;
        }
        size_t colon = line.find(':');
        if (colon != std::string::npos) {
            std::string key = line.substr(0, colon);
            std::string val = line.substr(colon + 1);
            size_t first = val.find_first_not_of(" \t");
            if (first != std::string::npos) val = val.substr(first);
            if (equalsIgnoreCaseAscii(key, "Content-Length")) {
                contentLength = static_cast<size_t>(std::strtoull(val.c_str(), nullptr, 10));
                gotHeader = true;
            }
        }
    }

    if (!gotHeader || contentLength == 0) return false;
    outBody.resize(contentLength);
    in.read(outBody.data(), static_cast<std::streamsize>(contentLength));
    return static_cast<size_t>(in.gcount()) == contentLength;
}

void writeLspMessage(std::ostream& out, const json& msg) {
    std::string body = msg.dump(-1, ' ', false, json::error_handler_t::replace);
    out << "Content-Length: " << body.size() << "\r\n\r\n" << body;
    out.flush();
}

void publishDiagnostics(std::ostream& out,
                        const std::string& uri,
                        const std::string& text) {
    writeLspMessage(out, {
        {"jsonrpc", "2.0"},
        {"method", "textDocument/publishDiagnostics"},
        {"params", {
            {"uri", uri},
            {"diagnostics", diagnoseDocument(uri, text)},
        }},
    });
}

} // namespace

int runServer() {
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif

    std::unordered_map<std::string, std::string> documents;
    bool shutdownRequested = false;

    std::string raw;
    while (readLspMessage(std::cin, raw)) {
        json msg;
        try {
            msg = json::parse(raw);
        } catch (const std::exception&) {
            continue;
        }

        const bool hasId = msg.contains("id") && !msg["id"].is_null();
        const std::string method = msg.value("method", "");
        const json params = msg.contains("params") ? msg["params"] : json::object();

        if (!hasId) {
            if (method == "exit") {
                return shutdownRequested ? 0 : 1;
            }
            if (method == "textDocument/didOpen" && params.contains("textDocument")) {
                const auto& td = params["textDocument"];
                std::string uri = td.value("uri", "");
                std::string text = td.value("text", "");
                documents[uri] = text;
                publishDiagnostics(std::cout, uri, text);
            } else if (method == "textDocument/didChange" && params.contains("textDocument")) {
                std::string uri = params["textDocument"].value("uri", "");
                if (params.contains("contentChanges") && params["contentChanges"].is_array() &&
                    !params["contentChanges"].empty()) {
                    std::string text = params["contentChanges"].back().value("text", "");
                    documents[uri] = text;
                    publishDiagnostics(std::cout, uri, text);
                }
            } else if (method == "textDocument/didClose" && params.contains("textDocument")) {
                std::string uri = params["textDocument"].value("uri", "");
                documents.erase(uri);
                writeLspMessage(std::cout, {
                    {"jsonrpc", "2.0"},
                    {"method", "textDocument/publishDiagnostics"},
                    {"params", {{"uri", uri}, {"diagnostics", json::array()}}},
                });
            }
            continue;
        }

        const json id = msg["id"];
        if (method == "initialize") {
            writeLspMessage(std::cout, {
                {"jsonrpc", "2.0"},
                {"id", id},
                {"result", {
                    {"capabilities", {
                        {"positionEncoding", "utf-16"},
                        {"textDocumentSync", 1}, // Full
                        {"completionProvider", {
                            {"triggerCharacters", json::array({" ", "("})},
                        }},
                        {"documentSymbolProvider", true},
                        {"hoverProvider", true},
                        {"definitionProvider", true},
                        {"signatureHelpProvider", {
                            {"triggerCharacters", json::array({"(", ","})},
                        }},
                    }},
                    {"serverInfo", {
                        {"name", "algo-lsp"},
                        {"version", "1.1.3"},
                    }},
                }},
            });
        } else if (method == "shutdown") {
            shutdownRequested = true;
            writeLspMessage(std::cout, {
                {"jsonrpc", "2.0"},
                {"id", id},
                {"result", nullptr},
            });
        } else if (method == "textDocument/completion") {
            std::string uri = params.value("textDocument", json::object()).value("uri", "");
            int line = params.value("position", json::object()).value("line", 0);
            int ch = params.value("position", json::object()).value("character", 0);
            auto it = documents.find(uri);
            const std::string empty;
            const std::string& text = (it != documents.end()) ? it->second : empty;
            writeLspMessage(std::cout, {
                {"jsonrpc", "2.0"},
                {"id", id},
                {"result", completeAt(uri, text, line, ch)},
            });
        } else if (method == "textDocument/documentSymbol") {
            std::string uri = params.value("textDocument", json::object()).value("uri", "");
            auto it = documents.find(uri);
            const std::string empty;
            const std::string& text = (it != documents.end()) ? it->second : empty;
            writeLspMessage(std::cout, {
                {"jsonrpc", "2.0"},
                {"id", id},
                {"result", documentSymbols(uri, text)},
            });
        } else if (method == "textDocument/hover") {
            std::string uri = params.value("textDocument", json::object()).value("uri", "");
            int line = params.value("position", json::object()).value("line", 0);
            int ch = params.value("position", json::object()).value("character", 0);
            auto it = documents.find(uri);
            const std::string empty;
            const std::string& text = (it != documents.end()) ? it->second : empty;
            writeLspMessage(std::cout, {
                {"jsonrpc", "2.0"},
                {"id", id},
                {"result", hoverAt(uri, text, line, ch)},
            });
        } else if (method == "textDocument/definition") {
            std::string uri = params.value("textDocument", json::object()).value("uri", "");
            int line = params.value("position", json::object()).value("line", 0);
            int ch = params.value("position", json::object()).value("character", 0);
            auto it = documents.find(uri);
            const std::string empty;
            const std::string& text = (it != documents.end()) ? it->second : empty;
            writeLspMessage(std::cout, {
                {"jsonrpc", "2.0"},
                {"id", id},
                {"result", definitionAt(uri, text, line, ch)},
            });
        } else if (method == "textDocument/signatureHelp") {
            std::string uri = params.value("textDocument", json::object()).value("uri", "");
            int line = params.value("position", json::object()).value("line", 0);
            int ch = params.value("position", json::object()).value("character", 0);
            auto it = documents.find(uri);
            const std::string empty;
            const std::string& text = (it != documents.end()) ? it->second : empty;
            writeLspMessage(std::cout, {
                {"jsonrpc", "2.0"},
                {"id", id},
                {"result", signatureHelpAt(uri, text, line, ch)},
            });
        } else {
            writeLspMessage(std::cout, {
                {"jsonrpc", "2.0"},
                {"id", id},
                {"error", {
                    {"code", -32601},
                    {"message", "Method not found: " + method},
                }},
            });
        }
    }

    return shutdownRequested ? 0 : 1;
}

} // namespace algo::lsp
