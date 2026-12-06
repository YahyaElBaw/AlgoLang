#include "Diag.h"
#include <cstdio>
#include <utility>

namespace algo {

static std::string gFile = "<entrée>";
static int gErrors = 0;
static bool gPrintToStderr = true;
static std::vector<Diagnostic>* gCollector = nullptr;

DiagSession::DiagSession(bool printToStderr)
    : prevCollector(gCollector),
      prevPrintToStderr(gPrintToStderr),
      prevErrors(gErrors),
      prevFile(gFile) {
    gCollector = &diags;
    gPrintToStderr = printToStderr;
    gErrors = 0;
}

DiagSession::~DiagSession() {
    gCollector = prevCollector;
    gPrintToStderr = prevPrintToStderr;
    gErrors = prevErrors;
    gFile = std::move(prevFile);
}

void setSourceFile(const std::string& name) { gFile = name; }

void error(Loc loc, const std::string& msg) { error(loc, Loc{}, msg); }

void error(Loc loc, Loc endLoc, const std::string& msg) {
    if (gCollector) {
        gCollector->push_back(Diagnostic{loc, endLoc, msg});
    }
    if (gPrintToStderr) {
        std::fprintf(stderr, "%s:%d:%d: erreur : %s\n",
                     gFile.c_str(), loc.line, loc.col, msg.c_str());
    }
    ++gErrors;
}

void fatal(Loc loc, const std::string& msg) { fatal(loc, Loc{}, msg); }

void fatal(Loc loc, Loc endLoc, const std::string& msg) {
    error(loc, endLoc, msg);
    throw CompileError(Diagnostic{loc, endLoc, msg});
}

int errorCount() { return gErrors; }

} // namespace algo
