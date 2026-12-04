// Parser.h - recursive-descent parser building the AST.
#pragma once
#include "AST.h"
#include "Lexer.h"

#include <initializer_list>
#include <map>
#include <memory>
#include <vector>

namespace algo {

class Parser {
public:
    explicit Parser(std::vector<Token> tokens) : toks(std::move(tokens)) {}
    std::unique_ptr<Program> parseProgram();

private:
    std::vector<Token> toks;
    size_t pos = 0;
    bool inFunction = false;                 // is "Retourner expr" allowed?
    std::map<std::string, long long> intConsts; // for array bounds: Tableau[1..N]

    // Token helpers
    const Token& peek(size_t k = 0) const;
    bool check(Tok t) const { return peek().kind == t; }
    bool match(Tok t);
    const Token& expect(Tok t, const char* context);
    [[noreturn]] void unexpected(const char* expected);

    // Declarations
    void parseConsts(Program& prog);
    void parseVars(std::vector<VarDeclPtr>& out);
    std::unique_ptr<Subprogram> parseSubprogram();
    void parseParams(Subprogram& sp);
    std::vector<std::pair<std::string, Loc>> parseIdentList();
    TypePtr parseType();
    long long parseBound();
    ExprPtr parseLiteral();

    // Statements
    Block parseBlock(std::initializer_list<Tok> terminators);
    StmtPtr parseStatement();
    StmtPtr parseIf();
    StmtPtr parseWhile();
    StmtPtr parseFor();
    StmtPtr parseRepeat();

    // Expressions, lowest to highest precedence
    ExprPtr parseExpr();
    ExprPtr parseOr();
    ExprPtr parseAnd();
    ExprPtr parseNot();
    ExprPtr parseComparison();
    ExprPtr parseAdditive();
    ExprPtr parseMultiplicative();
    ExprPtr parseUnary();
    ExprPtr parsePostfix();
    ExprPtr parsePrimary();
    std::vector<ExprPtr> parseArgs();
};

} // namespace algo
