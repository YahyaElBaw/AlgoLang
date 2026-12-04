// Sema.h - name resolution and type checking.
#pragma once
#include "AST.h"

#include <map>
#include <string>

namespace algo {

class Sema {
public:
    // Returns true when the program has no semantic errors.
    bool check(Program& prog);

private:
    std::map<std::string, ConstDecl*> consts;
    std::map<std::string, Subprogram*> subprograms;
    std::map<std::string, VarDecl*> locals; // current scope: params + local variables
    Subprogram* current = nullptr;          // null while checking the main algorithm

    void declareLocal(VarDecl& v);
    void checkSubprogram(Subprogram& sp);
    void checkBlock(Block& block);
    void checkStmt(Stmt& s);
    TypePtr checkExpr(ExprPtr& e);
    TypePtr checkBinary(Binary& b);
    TypePtr checkCall(Call& c);
    void expectBool(ExprPtr& e, const char* what);
    void expectLValue(Expr& e, const char* what);

    static bool isLValue(const Expr& e);
    static bool assignable(const Type& target, const Type& value);
    static void coerce(ExprPtr& e, const Type& target);
};

} // namespace algo
