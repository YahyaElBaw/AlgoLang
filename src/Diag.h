// Diag.h - source locations and error reporting (messages in French).
#pragma once
#include <string>

namespace algo {

struct Loc {
    int line = 0, col = 0;
};

void setSourceFile(const std::string& name);

// Report an error and keep going (used by Sema to list several errors).
void error(Loc loc, const std::string& msg);

// Report an error and stop compilation (used by Lexer and Parser).
[[noreturn]] void fatal(Loc loc, const std::string& msg);

int errorCount();

} // namespace algo
