#include "Parser.h"

namespace algo {

// ----------------------------- helpers -----------------------------

const Token& Parser::peek(size_t k) const {
    size_t p = pos + k;
    return p < toks.size() ? toks[p] : toks.back(); // last token is Eof
}

bool Parser::match(Tok t) {
    if (!check(t)) return false;
    ++pos;
    return true;
}

const Token& Parser::expect(Tok t, const char* context) {
    if (!check(t)) {
        const Token& pk = peek();
        fatal(pk.loc, pk.endLoc, std::string("« ") + tokName(t) + " » attendu " + context);
    }
    return toks[pos++];
}

void Parser::unexpected(const char* expected) {
    const Token& t = peek();
    std::string found = t.kind == Tok::Eof ? "la fin du fichier" : "« " + t.text + " »";
    fatal(t.loc, t.endLoc, std::string(expected) + " attendu, mais trouvé " + found);
}

// --------------------------- declarations --------------------------

// Algorithme Nom { Const | Var | Fonction | Procédure } Début bloc Fin
std::unique_ptr<Program> Parser::parseProgram() {
    auto prog = std::make_unique<Program>();
    expect(Tok::KwAlgorithme, "au début du programme");
    prog->name = expect(Tok::Ident, "après « Algorithme »").text;
    for (;;) {
        if (check(Tok::KwConst)) parseConsts(*prog);
        else if (check(Tok::KwVar)) parseVars(prog->locals);
        else if (check(Tok::KwFonction) || check(Tok::KwProcedure))
            prog->subprograms.push_back(parseSubprogram());
        else break;
    }
    expect(Tok::KwDebut, "avant le corps de l'algorithme");
    prog->body = parseBlock({Tok::KwFin});
    expect(Tok::KwFin, "à la fin de l'algorithme");
    if (!check(Tok::Eof)) unexpected("fin du fichier");
    return prog;
}

// Const N = 10  PI = 3.14159 ...
void Parser::parseConsts(Program& prog) {
    ++pos; // Const
    do {
        auto c = std::make_unique<ConstDecl>();
        c->loc = peek().loc;
        c->name = expect(Tok::Ident, "(nom de constante)").text;
        expect(Tok::Eq, "après le nom de la constante");
        c->value = parseLiteral();
        if (c->value->kind == ExprKind::IntLit)
            intConsts[c->name] = static_cast<IntLit&>(*c->value).value;
        match(Tok::Semicolon);
        prog.consts.push_back(std::move(c));
    } while (check(Tok::Ident));
}

ExprPtr Parser::parseLiteral() {
    Loc loc = peek().loc;
    bool neg = match(Tok::Minus);
    const Token& t = peek();
    switch (t.kind) {
        case Tok::IntLit: ++pos; return std::make_unique<IntLit>(loc, neg ? -t.ival : t.ival);
        case Tok::RealLit: ++pos; return std::make_unique<RealLit>(loc, neg ? -t.rval : t.rval);
        default: break;
    }
    if (neg) unexpected("nombre");
    switch (t.kind) {
        case Tok::StrLit: ++pos; return std::make_unique<StrLit>(loc, t.text);
        case Tok::CharLit: ++pos; return std::make_unique<CharLit>(loc, static_cast<char>(t.ival));
        case Tok::KwVrai: ++pos; return std::make_unique<BoolLit>(loc, true);
        case Tok::KwFaux: ++pos; return std::make_unique<BoolLit>(loc, false);
        default: unexpected("valeur littérale");
    }
}

// Var a, b : Entier  t : Tableau[1..10] de Réel ...
void Parser::parseVars(std::vector<VarDeclPtr>& out) {
    ++pos; // Var
    do {
        auto names = parseIdentList();
        expect(Tok::Colon, "après les noms de variables");
        TypePtr type = parseType();
        for (auto& [name, loc] : names)
            out.push_back(std::make_unique<VarDecl>(VarDecl{name, type, loc}));
        match(Tok::Semicolon);
    } while (check(Tok::Ident));
}

std::vector<std::pair<std::string, Loc>> Parser::parseIdentList() {
    std::vector<std::pair<std::string, Loc>> names;
    do {
        const Token& t = expect(Tok::Ident, "(nom de variable)");
        names.emplace_back(t.text, t.loc);
    } while (match(Tok::Comma));
    return names;
}

// Entier | Réel | Booléen | Caractère | Chaîne
// | Tableau [lo..hi {, lo..hi}] de Type
TypePtr Parser::parseType() {
    switch (peek().kind) {
        case Tok::KwEntier: ++pos; return Type::get(TypeKind::Integer);
        case Tok::KwReel: ++pos; return Type::get(TypeKind::Real);
        case Tok::KwBooleen: ++pos; return Type::get(TypeKind::Boolean);
        case Tok::KwCaractere: ++pos; return Type::get(TypeKind::Char);
        case Tok::KwChaine: ++pos; return Type::get(TypeKind::String);
        case Tok::KwTableau: {
            Loc loc = peek().loc;
            ++pos;
            expect(Tok::LBracket, "après « Tableau »");
            std::vector<std::pair<long long, long long>> dims;
            do {
                long long first = parseBound();
                if (match(Tok::DotDot)) {
                    long long hi = parseBound();
                    if (hi < first) fatal(loc, "borne supérieure plus petite que la borne inférieure");
                    dims.emplace_back(first, hi);
                } else {
                    if (first < 1) fatal(loc, "taille de tableau invalide (doit être >= 1)");
                    dims.emplace_back(0, first - 1);
                }
            } while (match(Tok::Comma));
            expect(Tok::RBracket, "après les bornes du tableau");
            expect(Tok::KwDe, "dans « Tableau[..] de Type »");
            TypePtr t = parseType();
            // Tableau[1..3, 1..4] de X == Tableau[1..3] de Tableau[1..4] de X
            // Tableau[N] de X == Tableau[0..N-1] de X
            for (auto it = dims.rbegin(); it != dims.rend(); ++it)
                t = Type::array(it->first, it->second, t);
            return t;
        }
        default: unexpected("type (Entier, Réel, Booléen, Caractère, Chaîne, Tableau)");
    }
}

// An array bound: an integer literal, or an integer constant declared earlier.
long long Parser::parseBound() {
    bool neg = match(Tok::Minus);
    const Token& t = peek();
    long long v;
    if (t.kind == Tok::IntLit) v = t.ival;
    else if (t.kind == Tok::Ident && intConsts.count(t.text)) v = intConsts[t.text];
    else unexpected("borne de tableau (entier ou constante entière)");
    ++pos;
    return neg ? -v : v;
}

// Fonction nom(params) : Type [Var ...] Début ... FinFonction
// Procédure nom(params)       [Var ...] Début ... FinProcédure
std::unique_ptr<Subprogram> Parser::parseSubprogram() {
    auto sp = std::make_unique<Subprogram>();
    bool isFunc = check(Tok::KwFonction);
    sp->loc = peek().loc;
    ++pos;
    sp->name = expect(Tok::Ident, isFunc ? "après « Fonction »" : "après « Procédure »").text;
    if (check(Tok::LParen)) parseParams(*sp);
    if (isFunc) {
        expect(Tok::Colon, "avant le type de retour de la fonction");
        sp->returnType = parseType();
    } else {
        sp->returnType = Type::get(TypeKind::Void);
    }
    while (check(Tok::KwVar)) parseVars(sp->locals);
    expect(Tok::KwDebut, "avant le corps du sous-programme");
    inFunction = isFunc;
    sp->body = parseBlock({Tok::KwFin, Tok::KwFinFonction, Tok::KwFinProcedure});
    inFunction = false;
    if (!match(Tok::KwFin) && !match(isFunc ? Tok::KwFinFonction : Tok::KwFinProcedure))
        unexpected(isFunc ? "« FinFonction »" : "« FinProcédure »");
    return sp;
}

// ( [Var] a, b : Type ; [Var] c : Type ... )
void Parser::parseParams(Subprogram& sp) {
    expect(Tok::LParen, "");
    if (!check(Tok::RParen)) {
        do {
            bool byRef = match(Tok::KwVar);
            auto names = parseIdentList();
            expect(Tok::Colon, "après le nom du paramètre");
            TypePtr type = parseType();
            for (auto& [name, loc] : names) {
                auto p = std::make_unique<VarDecl>(VarDecl{name, type, loc});
                p->isParam = true;
                p->byRef = byRef;
                sp.params.push_back(std::move(p));
            }
        } while (match(Tok::Semicolon) || match(Tok::Comma));
    }
    expect(Tok::RParen, "à la fin des paramètres");
}

// ---------------------------- statements ---------------------------

Block Parser::parseBlock(std::initializer_list<Tok> terminators) {
    Block block;
    auto atEnd = [&] {
        for (Tok t : terminators)
            if (check(t)) return true;
        return check(Tok::Eof);
    };
    while (!atEnd()) {
        block.push_back(parseStatement());
        match(Tok::Semicolon); // optional separators are tolerated
    }
    return block;
}

StmtPtr Parser::parseStatement() {
    Loc loc = peek().loc;
    switch (peek().kind) {
        case Tok::KwSi: return parseIf();
        case Tok::KwTantQue: return parseWhile();
        case Tok::KwPour: return parseFor();
        case Tok::KwRepeter: return parseRepeat();
        case Tok::KwEcrire: {
            ++pos;
            auto w = std::make_unique<Write>(loc);
            w->args = parseArgs();
            return w;
        }
        case Tok::KwLire: {
            ++pos;
            auto r = std::make_unique<Read>(loc);
            r->targets = parseArgs();
            return r;
        }
        case Tok::KwRetourner: {
            ++pos;
            ExprPtr value = inFunction ? parseExpr() : nullptr;
            return std::make_unique<Return>(loc, std::move(value));
        }
        case Tok::Ident: {
            // nom(...) -> procedure call; otherwise cible ← expression
            if (peek(1).kind == Tok::LParen) {
                std::string name = peek().text;
                ++pos;
                auto call = std::make_unique<Call>(loc, name, parseArgs());
                return std::make_unique<CallStmt>(loc, std::move(call));
            }
            ExprPtr target = parsePostfix();
            expect(Tok::Assign, "(affectation) après la variable");
            return std::make_unique<Assign>(loc, std::move(target), parseExpr());
        }
        default: unexpected("instruction");
    }
}

// Si c Alors ... {SinonSi c Alors ...} [Sinon ...] FinSi
StmtPtr Parser::parseIf() {
    auto s = std::make_unique<If>(peek().loc);
    do {
        ++pos; // Si / SinonSi
        If::Branch br;
        br.cond = parseExpr();
        expect(Tok::KwAlors, "après la condition");
        br.body = parseBlock({Tok::KwSinonSi, Tok::KwSinon, Tok::KwFinSi});
        s->branches.push_back(std::move(br));
    } while (check(Tok::KwSinonSi));
    if (match(Tok::KwSinon)) s->elseBody = parseBlock({Tok::KwFinSi});
    expect(Tok::KwFinSi, "pour fermer le « Si »");
    return s;
}

// TantQue condition Faire ... FinTantQue
StmtPtr Parser::parseWhile() {
    auto s = std::make_unique<While>(peek().loc);
    ++pos;
    s->cond = parseExpr();
    expect(Tok::KwFaire, "après la condition du « TantQue »");
    s->body = parseBlock({Tok::KwFinTantQue});
    expect(Tok::KwFinTantQue, "pour fermer le « TantQue »");
    return s;
}

// Pour index de debut a fin [Pas p] Faire ... FinPour
StmtPtr Parser::parseFor() {
    auto s = std::make_unique<For>(peek().loc);
    ++pos;
    const Token& v = expect(Tok::Ident, "après « Pour »");
    s->var = std::make_unique<VarRef>(v.loc, v.text);
    if (!match(Tok::KwDe) && !match(Tok::Assign)) unexpected("« de » ou « ← »");
    s->from = parseExpr();
    // "a" is a valid variable name elsewhere, so it is only a keyword here ("à" also works)
    bool to = match(Tok::KwA);
    if (!to && check(Tok::Ident) && peek().text == "a") { ++pos; to = true; }
    if (!to) unexpected("« a »");
    s->to = parseExpr();
    if (match(Tok::KwPas)) s->step = parseExpr();
    expect(Tok::KwFaire, "après les bornes du « Pour »");
    s->body = parseBlock({Tok::KwFinPour});
    expect(Tok::KwFinPour, "pour fermer le « Pour »");
    return s;
}

// Répéter ... Jusqu'à c
StmtPtr Parser::parseRepeat() {
    auto s = std::make_unique<Repeat>(peek().loc);
    ++pos;
    s->body = parseBlock({Tok::KwJusqua});
    expect(Tok::KwJusqua, "pour fermer le « Répéter »");
    s->cond = parseExpr();
    return s;
}

// --------------------------- expressions ---------------------------
// ou < et < non < = <> <= > >= < + - < * / div mod < unary - < postfix

ExprPtr Parser::parseExpr() { return parseOr(); }

ExprPtr Parser::parseOr() {
    ExprPtr e = parseAnd();
    while (check(Tok::KwOu)) {
        Loc loc = peek().loc;
        ++pos;
        e = std::make_unique<Binary>(loc, Op::Or, std::move(e), parseAnd());
    }
    return e;
}

ExprPtr Parser::parseAnd() {
    ExprPtr e = parseNot();
    while (check(Tok::KwEt)) {
        Loc loc = peek().loc;
        ++pos;
        e = std::make_unique<Binary>(loc, Op::And, std::move(e), parseNot());
    }
    return e;
}

ExprPtr Parser::parseNot() {
    if (check(Tok::KwNon)) {
        Loc loc = peek().loc;
        ++pos;
        return std::make_unique<Unary>(loc, Op::Not, parseNot());
    }
    return parseComparison();
}

ExprPtr Parser::parseComparison() {
    ExprPtr e = parseAdditive();
    Op op;
    switch (peek().kind) {
        case Tok::Eq: op = Op::Eq; break;
        case Tok::Ne: op = Op::Ne; break;
        case Tok::Lt: op = Op::Lt; break;
        case Tok::Le: op = Op::Le; break;
        case Tok::Gt: op = Op::Gt; break;
        case Tok::Ge: op = Op::Ge; break;
        default: return e;
    }
    Loc loc = peek().loc;
    ++pos;
    return std::make_unique<Binary>(loc, op, std::move(e), parseAdditive()); // non-associative
}

ExprPtr Parser::parseAdditive() {
    ExprPtr e = parseMultiplicative();
    while (check(Tok::Plus) || check(Tok::Minus)) {
        Op op = check(Tok::Plus) ? Op::Add : Op::Sub;
        Loc loc = peek().loc;
        ++pos;
        e = std::make_unique<Binary>(loc, op, std::move(e), parseMultiplicative());
    }
    return e;
}

ExprPtr Parser::parseMultiplicative() {
    ExprPtr e = parseUnary();
    for (;;) {
        Op op;
        switch (peek().kind) {
            case Tok::Star: op = Op::Mul; break;
            case Tok::Slash: op = Op::Div; break;
            case Tok::KwDiv: op = Op::IDiv; break;
            case Tok::KwMod: op = Op::Mod; break;
            default: return e;
        }
        Loc loc = peek().loc;
        ++pos;
        e = std::make_unique<Binary>(loc, op, std::move(e), parseUnary());
    }
}

ExprPtr Parser::parseUnary() {
    Loc loc = peek().loc;
    if (match(Tok::Minus)) return std::make_unique<Unary>(loc, Op::Neg, parseUnary());
    if (match(Tok::Plus)) return parseUnary();
    return parsePostfix();
}

// primary { "[" expr {"," expr} "]" }   t[i, j] == t[i][j]
ExprPtr Parser::parsePostfix() {
    ExprPtr e = parsePrimary();
    while (check(Tok::LBracket)) {
        ++pos;
        do {
            Loc loc = peek().loc;
            e = std::make_unique<Index>(loc, std::move(e), parseExpr());
        } while (match(Tok::Comma));
        expect(Tok::RBracket, "après l'indice");
    }
    return e;
}

ExprPtr Parser::parsePrimary() {
    const Token& t = peek();
    Loc loc = t.loc;
    switch (t.kind) {
        case Tok::IntLit: case Tok::RealLit: case Tok::StrLit:
        case Tok::CharLit: case Tok::KwVrai: case Tok::KwFaux:
            return parseLiteral();
        case Tok::LParen: {
            ++pos;
            ExprPtr e = parseExpr();
            expect(Tok::RParen, "pour fermer la parenthèse");
            return e;
        }
        case Tok::Ident: {
            std::string name = t.text;
            ++pos;
            if (check(Tok::LParen)) return std::make_unique<Call>(loc, name, parseArgs());
            return std::make_unique<VarRef>(loc, name);
        }
        default: unexpected("expression");
    }
}

// "(" [expr {"," expr}] ")"
std::vector<ExprPtr> Parser::parseArgs() {
    std::vector<ExprPtr> args;
    expect(Tok::LParen, "");
    if (!check(Tok::RParen)) {
        do args.push_back(parseExpr());
        while (match(Tok::Comma));
    }
    expect(Tok::RParen, "à la fin des arguments");
    return args;
}

} // namespace algo
