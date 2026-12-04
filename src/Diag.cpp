#include "Diag.h"
#include <cstdio>
#include <cstdlib>

namespace algo {

static std::string gFile = "<entrée>";
static int gErrors = 0;

void setSourceFile(const std::string& name) { gFile = name; }

void error(Loc loc, const std::string& msg) {
    std::fprintf(stderr, "%s:%d:%d: erreur : %s\n",
                 gFile.c_str(), loc.line, loc.col, msg.c_str());
    ++gErrors;
}

void fatal(Loc loc, const std::string& msg) {
    error(loc, msg);
    std::exit(1);
}

int errorCount() { return gErrors; }

} // namespace algo
