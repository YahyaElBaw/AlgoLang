// lsp/Analysis.h - LSP position math, diagnostics, completions, and document symbols.
#pragma once
#include "Diag.h"

#include <nlohmann/json.hpp>
#include <string>

namespace algo::lsp {

struct LspPosition {
    int line = 0;      // 0-based
    int character = 0; // 0-based UTF-16 code units
};

struct LspRange {
    LspPosition start;
    LspPosition end;
};

// Converts 1-based Algo (line, code-point col) to 0-based LSP (line, UTF-16 offset).
LspPosition toLspPosition(const std::string& source, Loc loc);

// Computes an LSP range for a compiler Diagnostic, extending to word end if endLoc is unset.
LspRange toLspRange(const std::string& source, const Diagnostic& diag);

// Analyses a document and returns an LSP Diagnostic[] JSON array.
nlohmann::json diagnoseDocument(const std::string& uri, const std::string& source);

// Returns LSP CompletionItem[] JSON array at the given 0-based LSP cursor position.
nlohmann::json completeAt(const std::string& uri,
                          const std::string& source,
                          int lspLine,
                          int lspCharacter);

// Returns hierarchical LSP DocumentSymbol[] JSON array for the document.
nlohmann::json documentSymbols(const std::string& uri, const std::string& source);

// Returns LSP Hover object or null if nothing hoverable at cursor.
nlohmann::json hoverAt(const std::string& uri,
                       const std::string& source,
                       int lspLine,
                       int lspCharacter);

// Returns LSP Location object for the symbol under cursor, or null.
nlohmann::json definitionAt(const std::string& uri,
                            const std::string& source,
                            int lspLine,
                            int lspCharacter);

// Returns LSP SignatureHelp object when cursor is inside a call's arguments, or null.
nlohmann::json signatureHelpAt(const std::string& uri,
                               const std::string& source,
                               int lspLine,
                               int lspCharacter);

} // namespace algo::lsp
