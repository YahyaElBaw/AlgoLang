// Diag.h - source locations, compile error exception, and diagnostic collection.
#pragma once
#include <stdexcept>
#include <string>
#include <vector>

namespace algo {

struct Loc {
    int line = 0, col = 0; // 1-based line and code-point column
};

struct Diagnostic {
    Loc loc;
    Loc endLoc; // exclusive end on same line when known; {0, 0} otherwise
    std::string message;
};

struct CompileError : public std::runtime_error {
    Diagnostic diag;
    explicit CompileError(Diagnostic d)
        : std::runtime_error(d.message), diag(std::move(d)) {}
};

// Scoped diagnostic capture for embedded callers (CLI check, tests, LSP).
// Restores the previous diagnostic state automatically on destruction.
class DiagSession {
public:
    explicit DiagSession(bool printToStderr = false);
    ~DiagSession();
    DiagSession(const DiagSession&) = delete;
    DiagSession& operator=(const DiagSession&) = delete;

    std::vector<Diagnostic>& diagnostics() { return diags; }
    const std::vector<Diagnostic>& diagnostics() const { return diags; }

private:
    std::vector<Diagnostic> diags;
    std::vector<Diagnostic>* prevCollector = nullptr;
    bool prevPrintToStderr = true;
    int prevErrors = 0;
    std::string prevFile;
};

void setSourceFile(const std::string& name);

// Report an error and keep going (used by Sema to list several errors).
void error(Loc loc, const std::string& msg);
void error(Loc loc, Loc endLoc, const std::string& msg);

// Report an error and stop compilation by throwing CompileError.
[[noreturn]] void fatal(Loc loc, const std::string& msg);
[[noreturn]] void fatal(Loc loc, Loc endLoc, const std::string& msg);

int errorCount();

} // namespace algo
