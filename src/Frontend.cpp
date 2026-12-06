#include "Frontend.h"
#include "Lexer.h"
#include "Parser.h"
#include "Sema.h"

namespace algo {

AnalysisResult analyzeSource(const std::string& filename,
                             const std::string& source,
                             bool printErrors) {
    AnalysisResult result;
    DiagSession session(printErrors);
    setSourceFile(filename);

    try {
        std::vector<Token> tokens = lex(source);
        Parser parser(std::move(tokens));
        result.program = parser.parseProgram();
        Sema sema;
        bool semOk = sema.check(*result.program);
        result.ok = semOk && session.diagnostics().empty();
    } catch (const CompileError&) {
        result.ok = false;
    }

    result.diagnostics = std::move(session.diagnostics());
    return result;
}

} // namespace algo
