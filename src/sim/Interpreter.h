// sim/Interpreter.h - pure C++ AST simulator reusing algo_frontend (no LLVM dependency).
#pragma once
#include <cstdint>
#include <string>

namespace algo::sim {

struct RunResult {
    int exitCode = 0; // 0 = ok, 1 = compile or input error, 2 = runtime trap
    std::string stdoutText;
    std::string stderrText;
    std::uint64_t stepsExecuted = 0;
};

// Compiles (lex + parse + sema) and executes `source` with simulated stdin.
RunResult runSource(const std::string& filename,
                    const std::string& source,
                    const std::string& stdinText = "",
                    std::uint64_t maxSteps = 2000000);

} // namespace algo::sim
