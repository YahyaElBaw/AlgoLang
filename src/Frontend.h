// Frontend.h - reusable Lex + Parse + Sema entry point for CLI and embedded tooling.
#pragma once
#include "AST.h"
#include "Diag.h"

#include <memory>
#include <string>
#include <vector>

namespace algo {

struct AnalysisResult {
    std::unique_ptr<Program> program;
    std::vector<Diagnostic> diagnostics;
    bool ok = false;
};

// Runs lexing, parsing, and semantic checking on source text without terminating the process.
AnalysisResult analyzeSource(const std::string& filename,
                             const std::string& source,
                             bool printErrors = false);

} // namespace algo
