#include "Sema.h"

namespace algo {

static TypePtr T(TypeKind k) { return Type::get(k); }
static bool isError(const TypePtr& t) { return !t || t->is(TypeKind::Error); }

// ------------------------------ helpers ------------------------------

bool Sema::isLValue(const Expr& e) {
    if (e.kind == ExprKind::VarRef) return static_cast<const VarRef&>(e).decl != nullptr;
    if (e.kind == ExprKind::Index) {
        const auto& ix = static_cast<const Index&>(e);
        return isLValue(*ix.base);
    }
    return false;
}

// Same type, or an Entier stored into a Réel.
bool Sema::assignable(const Type& target, const Type& value) {
    return sameType(target, value) || (target.is(TypeKind::Real) && value.is(TypeKind::Integer));
}

// Wrap an Entier expression in an IntToReal node when a Réel is expected.
void Sema::coerce(ExprPtr& e, const Type& target) {
    if (target.is(TypeKind::Real) && e->type->is(TypeKind::Integer)) {
        e = std::make_unique<IntToReal>(std::move(e));
        e->type = T(TypeKind::Real);
    }
}

void Sema::expectBool(ExprPtr& e, const char* what) {
    TypePtr t = checkExpr(e);
    if (!isError(t) && !t->is(TypeKind::Boolean))
        error(e->loc, std::string(what) + " doit être un Booléen (trouvé : " + t->str() + ")");
}

void Sema::expectLValue(Expr& e, const char* what) {
    if (!isLValue(e)) error(e.loc, std::string(what) + " doit être une variable");
}

void Sema::declareLocal(VarDecl& v) {
    if (locals.count(v.name)) {
        error(v.loc, "« " + v.name + " » est déjà déclaré");
        return;
    }
    if (consts.count(v.name)) {
        error(v.loc, "« " + v.name + " » est déjà une constante");
        return;
    }
    locals[v.name] = &v;
}

// ------------------------------ program ------------------------------

bool Sema::check(Program& prog) {
    for (auto& c : prog.consts) {
        checkExpr(c->value);
        if (consts.count(c->name)) {
            error(c->loc, "constante « " + c->name + " » déjà déclarée");
            continue;
        }
        consts[c->name] = c.get();
    }
    // Register every subprogram first, so calls can appear before definitions
    // (and functions can be mutually recursive).
    for (auto& sp : prog.subprograms) {
        if (subprograms.count(sp->name)) {
            error(sp->loc, "sous-programme « " + sp->name + " » déjà défini");
            continue;
        }
        subprograms[sp->name] = sp.get();
    }
    for (auto& sp : prog.subprograms) checkSubprogram(*sp);

    locals.clear();
    current = nullptr;
    for (auto& v : prog.locals) declareLocal(*v);
    checkBlock(prog.body);
    return errorCount() == 0;
}

void Sema::checkSubprogram(Subprogram& sp) {
    locals.clear();
    current = &sp;
    for (auto& p : sp.params) declareLocal(*p);
    for (auto& v : sp.locals) declareLocal(*v);
    checkBlock(sp.body);
}

void Sema::checkBlock(Block& block) {
    for (auto& s : block) checkStmt(*s);
}

// ----------------------------- statements ----------------------------

void Sema::checkStmt(Stmt& s) {
    switch (s.kind) {
        case StmtKind::Assign: {
            auto& a = static_cast<Assign&>(s);
            TypePtr tt = checkExpr(a.target);
            TypePtr vt = checkExpr(a.value);
            if (a.target->kind == ExprKind::VarRef && static_cast<VarRef&>(*a.target).constant)
                error(a.target->loc, "impossible de modifier une constante");
            else if (!isError(tt))
                expectLValue(*a.target, "la cible d'une affectation");
            if (isError(tt) || isError(vt)) return;
            if (tt->is(TypeKind::Array)) error(a.loc, "l'affectation d'un tableau entier n'est pas permise");
            else if (!assignable(*tt, *vt))
                error(a.loc, "impossible d'affecter un " + vt->str() + " à une variable " + tt->str());
            else coerce(a.value, *tt);
            return;
        }
        case StmtKind::If: {
            auto& i = static_cast<If&>(s);
            for (auto& br : i.branches) {
                expectBool(br.cond, "la condition du « Si »");
                checkBlock(br.body);
            }
            checkBlock(i.elseBody);
            return;
        }
        case StmtKind::While: {
            auto& w = static_cast<While&>(s);
            expectBool(w.cond, "la condition du « TantQue »");
            checkBlock(w.body);
            return;
        }
        case StmtKind::Repeat: {
            auto& r = static_cast<Repeat&>(s);
            checkBlock(r.body);
            expectBool(r.cond, "la condition du « Jusqu'à »");
            return;
        }
        case StmtKind::For: {
            auto& f = static_cast<For&>(s);
            TypePtr vt = checkExpr(f.var);
            if (!isError(vt)) expectLValue(*f.var, "le compteur de boucle");
            if (!isError(vt) && !vt->is(TypeKind::Integer))
                error(f.var->loc, "le compteur d'une boucle « Pour » doit être un Entier");
            for (ExprPtr* e : {&f.from, &f.to, &f.step}) {
                if (!*e) continue;
                TypePtr t = checkExpr(*e);
                if (!isError(t) && !t->is(TypeKind::Integer))
                    error((*e)->loc, "les bornes et le pas d'une boucle « Pour » doivent être des Entiers");
            }
            checkBlock(f.body);
            return;
        }
        case StmtKind::Write: {
            for (auto& a : static_cast<Write&>(s).args) {
                TypePtr t = checkExpr(a);
                if (!isError(t) && !t->isScalar())
                    error(a->loc, "« Écrire » ne peut pas afficher un " + t->str());
            }
            return;
        }
        case StmtKind::Read: {
            for (auto& a : static_cast<Read&>(s).targets) {
                TypePtr t = checkExpr(a);
                if (!isError(t)) expectLValue(*a, "l'argument de « Lire »");
                if (!isError(t) && !t->isScalar())
                    error(a->loc, "« Lire » ne peut pas lire un " + t->str());
            }
            return;
        }
        case StmtKind::Return: {
            auto& r = static_cast<Return&>(s);
            if (!current) { error(r.loc, "« Retourner » est interdit dans l'algorithme principal"); return; }
            if (!r.value) return; // Procédure
            TypePtr t = checkExpr(r.value);
            if (isError(t)) return;
            if (!assignable(*current->returnType, *t))
                error(r.loc, "la fonction « " + current->name + " » doit retourner un " +
                             current->returnType->str() + ", pas un " + t->str());
            else coerce(r.value, *current->returnType);
            return;
        }
        case StmtKind::CallStmt:
            checkExpr(static_cast<CallStmt&>(s).call);
            return;
    }
}

// ----------------------------- expressions ---------------------------

TypePtr Sema::checkExpr(ExprPtr& e) {
    TypePtr t;
    switch (e->kind) {
        case ExprKind::IntLit: t = T(TypeKind::Integer); break;
        case ExprKind::RealLit: t = T(TypeKind::Real); break;
        case ExprKind::BoolLit: t = T(TypeKind::Boolean); break;
        case ExprKind::CharLit: t = T(TypeKind::Char); break;
        case ExprKind::StrLit: t = T(TypeKind::String); break;
        case ExprKind::IntToReal: t = T(TypeKind::Real); break;
        case ExprKind::VarRef: {
            auto& v = static_cast<VarRef&>(*e);
            if (auto it = locals.find(v.name); it != locals.end()) {
                v.decl = it->second;
                t = v.decl->type;
            } else if (auto c = consts.find(v.name); c != consts.end()) {
                v.constant = c->second->value.get();
                t = v.constant->type;
            } else {
                error(v.loc, "variable « " + v.name + " » non déclarée");
                t = T(TypeKind::Error);
            }
            break;
        }
        case ExprKind::Index: {
            auto& ix = static_cast<Index&>(*e);
            TypePtr bt = checkExpr(ix.base);
            TypePtr it = checkExpr(ix.index);
            t = T(TypeKind::Error);
            if (!isError(it) && !it->is(TypeKind::Integer))
                error(ix.index->loc, "un indice doit être un Entier");
            if (isError(bt)) break;
            if (bt->is(TypeKind::Array)) t = bt->elem;
            else if (bt->is(TypeKind::String)) t = T(TypeKind::Char);
            else error(ix.loc, "seul un tableau ou une Chaîne peut être indicé");
            break;
        }
        case ExprKind::Unary: {
            auto& u = static_cast<Unary&>(*e);
            TypePtr ot = checkExpr(u.operand);
            t = T(TypeKind::Error);
            if (isError(ot)) break;
            if (u.op == Op::Neg) {
                if (ot->isNumeric()) t = ot;
                else error(u.loc, "le « - » unaire attend un nombre");
            } else { // Not
                if (ot->is(TypeKind::Boolean)) t = ot;
                else error(u.loc, "« non » attend un Booléen");
            }
            break;
        }
        case ExprKind::Binary: t = checkBinary(static_cast<Binary&>(*e)); break;
        case ExprKind::Call: {
            auto& c = static_cast<Call&>(*e);
            t = checkCall(c);
            break;
        }
    }
    e->type = t;
    return t;
}

TypePtr Sema::checkBinary(Binary& b) {
    TypePtr l = checkExpr(b.lhs), r = checkExpr(b.rhs);
    if (isError(l) || isError(r)) return T(TypeKind::Error);
    auto fail = [&](const std::string& msg) {
        error(b.loc, msg + " (opérandes : " + l->str() + " et " + r->str() + ")");
        return T(TypeKind::Error);
    };
    // Promote Entier to Réel when the other side is a Réel.
    auto unifyNumeric = [&] {
        TypePtr res = (l->is(TypeKind::Real) || r->is(TypeKind::Real)) ?
                      T(TypeKind::Real) : T(TypeKind::Integer);
        coerce(b.lhs, *res);
        coerce(b.rhs, *res);
        return res;
    };
    switch (b.op) {
        case Op::Add:
            if (l->is(TypeKind::String) && r->is(TypeKind::String)) return l; // concatenation
            [[fallthrough]];
        case Op::Sub:
        case Op::Mul:
            if (!l->isNumeric() || !r->isNumeric()) return fail("opération arithmétique sur des non-nombres");
            return unifyNumeric();
        case Op::Div:
            if (!l->isNumeric() || !r->isNumeric()) return fail("« / » attend des nombres");
            coerce(b.lhs, *T(TypeKind::Real));
            coerce(b.rhs, *T(TypeKind::Real));
            return T(TypeKind::Real);
        case Op::IDiv:
        case Op::Mod:
            if (!l->is(TypeKind::Integer) || !r->is(TypeKind::Integer))
                return fail("« div » et « mod » attendent des Entiers");
            return T(TypeKind::Integer);
        case Op::Eq: case Op::Ne: case Op::Lt: case Op::Le: case Op::Gt: case Op::Ge: {
            bool ordering = b.op != Op::Eq && b.op != Op::Ne;
            if (l->isNumeric() && r->isNumeric()) unifyNumeric();
            else if (!sameType(*l, *r) || !l->isScalar()) return fail("comparaison de types incompatibles");
            else if (ordering && l->is(TypeKind::Boolean)) return fail("les Booléens ne s'ordonnent pas");
            return T(TypeKind::Boolean);
        }
        case Op::And:
        case Op::Or:
            if (!l->is(TypeKind::Boolean) || !r->is(TypeKind::Boolean))
                return fail("« et » / « ou » attendent des Booléens");
            return T(TypeKind::Boolean);
        default:
            return fail("opérateur inconnu");
    }
}

TypePtr Sema::checkCall(Call& c) {
    auto it = subprograms.find(c.name);
    if (it == subprograms.end()) {
        // Resolve predefined curriculum functions (unless shadowed by user subprogram).
        auto checkExactArity = [&](size_t expected) -> bool {
            if (c.args.size() != expected) {
                error(c.loc, "« " + c.name + " » attend " + std::to_string(expected) +
                             (expected == 1 ? " argument, " : " arguments, ") +
                             std::to_string(c.args.size()) + " donné(s)");
                for (auto& a : c.args) checkExpr(a);
                return false;
            }
            return true;
        };
        auto checkRealUnary = [&](BuiltinKind kind) -> TypePtr {
            c.builtin = kind;
            if (!checkExactArity(1)) return T(TypeKind::Real);
            TypePtr at = checkExpr(c.args[0]);
            if (!isError(at) && !assignable(*T(TypeKind::Real), *at))
                error(c.args[0]->loc, "« " + c.name + " » attend un Réel ou un Entier, " + at->str() + " donné");
            else if (!isError(at))
                coerce(c.args[0], *T(TypeKind::Real));
            return T(TypeKind::Real);
        };
        auto checkRealToIntUnary = [&](BuiltinKind kind) -> TypePtr {
            c.builtin = kind;
            if (!checkExactArity(1)) return T(TypeKind::Integer);
            TypePtr at = checkExpr(c.args[0]);
            if (!isError(at) && !assignable(*T(TypeKind::Real), *at))
                error(c.args[0]->loc, "« " + c.name + " » attend un Réel ou un Entier, " + at->str() + " donné");
            else if (!isError(at))
                coerce(c.args[0], *T(TypeKind::Real));
            return T(TypeKind::Integer);
        };
        auto checkStrUnary = [&](BuiltinKind kind, TypePtr ret) -> TypePtr {
            c.builtin = kind;
            if (!checkExactArity(1)) return ret;
            TypePtr at = checkExpr(c.args[0]);
            if (!isError(at) && !at->is(TypeKind::String))
                error(c.args[0]->loc, "« " + c.name + " » attend une Chaîne, " + at->str() + " donné");
            return ret;
        };

        const std::string& n = c.name;
        if (n == "long") {
            if (!checkExactArity(1)) return T(TypeKind::Integer);
            TypePtr at = checkExpr(c.args[0]);
            if (isError(at)) return T(TypeKind::Integer);
            if (at->is(TypeKind::String)) {
                c.builtin = BuiltinKind::Long;
                return T(TypeKind::Integer);
            }
            if (at->is(TypeKind::Array)) {
                c.builtin = BuiltinKind::ArrayLen;
                return T(TypeKind::Integer);
            }
            error(c.args[0]->loc, "« " + c.name + " » attend une Chaîne ou un Tableau, " + at->str() + " donné");
            return T(TypeKind::Integer);
        }
        if (n == "estnum") return checkStrUnary(BuiltinKind::IsNum, T(TypeKind::Boolean));
        if (n == "valeur") return checkStrUnary(BuiltinKind::StrToReal, T(TypeKind::Real));

        if (n == "racine" || n == "sqrt" || n == "racinecarree") return checkRealUnary(BuiltinKind::Sqrt);
        if (n == "sin") return checkRealUnary(BuiltinKind::Sin);
        if (n == "cos") return checkRealUnary(BuiltinKind::Cos);
        if (n == "tan") return checkRealUnary(BuiltinKind::Tan);
        if (n == "exp") return checkRealUnary(BuiltinKind::Exp);
        if (n == "ln") return checkRealUnary(BuiltinKind::Ln);

        if (n == "arrondi") return checkRealToIntUnary(BuiltinKind::Round);
        if (n == "ent") return checkRealToIntUnary(BuiltinKind::Floor);
        if (n == "tronque" || n == "tronc") return checkRealToIntUnary(BuiltinKind::Trunc);

        if (n == "min" || n == "max") {
            bool isMax = (n == "max");
            if (c.args.empty()) {
                error(c.loc, "« " + c.name + " » attend au moins 1 argument");
                return T(TypeKind::Error);
            }
            if (c.args.size() == 1) {
                TypePtr at = checkExpr(c.args[0]);
                if (isError(at)) return T(TypeKind::Error);
                if (at->is(TypeKind::Array)) {
                    if (at->elem->is(TypeKind::Integer)) {
                        c.builtin = isMax ? BuiltinKind::MaxArrayInt : BuiltinKind::MinArrayInt;
                        return T(TypeKind::Integer);
                    }
                    if (at->elem->is(TypeKind::Real)) {
                        c.builtin = isMax ? BuiltinKind::MaxArrayReal : BuiltinKind::MinArrayReal;
                        return T(TypeKind::Real);
                    }
                    error(c.args[0]->loc, "« " + c.name + " » attend un tableau de nombres");
                    return T(TypeKind::Error);
                }
                error(c.args[0]->loc, "« " + c.name + " » attend un tableau de nombres ou au moins 2 nombres");
                return T(TypeKind::Error);
            }
            bool anyReal = false;
            bool ok = true;
            for (size_t k = 0; k < c.args.size(); ++k) {
                TypePtr at = checkExpr(c.args[k]);
                if (isError(at)) {
                    ok = false;
                    continue;
                }
                if (!at->isNumeric()) {
                    error(c.args[k]->loc, "argument " + std::to_string(k + 1) + " de « " + c.name +
                                          " » : Entier ou Réel attendu, " + at->str() + " donné");
                    ok = false;
                } else if (at->is(TypeKind::Real)) {
                    anyReal = true;
                }
            }
            if (!ok) return T(TypeKind::Error);
            c.builtin = isMax ? BuiltinKind::MaxNums : BuiltinKind::MinNums;
            TypePtr resType = anyReal ? T(TypeKind::Real) : T(TypeKind::Integer);
            if (anyReal) {
                for (auto& a : c.args) coerce(a, *T(TypeKind::Real));
            }
            return resType;
        }

        if (n == "puiss" || n == "pow" || n == "puissance") {
            c.builtin = BuiltinKind::Pow;
            if (!checkExactArity(2)) return T(TypeKind::Real);
            for (size_t k = 0; k < 2; ++k) {
                TypePtr at = checkExpr(c.args[k]);
                if (!isError(at) && !assignable(*T(TypeKind::Real), *at))
                    error(c.args[k]->loc, "argument " + std::to_string(k + 1) + " de « " + c.name +
                                          " » : Réel ou Entier attendu, " + at->str() + " donné");
                else if (!isError(at))
                    coerce(c.args[k], *T(TypeKind::Real));
            }
            return T(TypeKind::Real);
        }

        if (n == "abs" || n == "carre") {
            bool isSq = (n == "carre");
            if (!checkExactArity(1)) return T(TypeKind::Real);
            TypePtr at = checkExpr(c.args[0]);
            if (isError(at)) return T(TypeKind::Error);
            if (at->is(TypeKind::Integer)) {
                c.builtin = isSq ? BuiltinKind::SqInt : BuiltinKind::AbsInt;
                return T(TypeKind::Integer);
            }
            if (at->is(TypeKind::Real)) {
                c.builtin = isSq ? BuiltinKind::SqReal : BuiltinKind::AbsReal;
                return T(TypeKind::Real);
            }
            error(c.args[0]->loc, "« " + c.name + " » attend un Entier ou un Réel, " + at->str() + " donné");
            return T(TypeKind::Error);
        }

        if (n == "alea") {
            if (c.args.size() != 1 && c.args.size() != 2) {
                error(c.loc, "« alea » attend 1 ou 2 argument(s) Entier, " +
                             std::to_string(c.args.size()) + " donné(s)");
                for (auto& a : c.args) checkExpr(a);
                return T(TypeKind::Integer);
            }
            c.builtin = (c.args.size() == 1) ? BuiltinKind::Rand1 : BuiltinKind::Rand2;
            for (size_t k = 0; k < c.args.size(); ++k) {
                TypePtr at = checkExpr(c.args[k]);
                if (!isError(at) && !at->is(TypeKind::Integer))
                    error(c.args[k]->loc, "argument " + std::to_string(k + 1) +
                                          " de « alea » : Entier attendu, " + at->str() + " donné");
            }
            return T(TypeKind::Integer);
        }

        if (n == "ord") {
            c.builtin = BuiltinKind::Ord;
            if (!checkExactArity(1)) return T(TypeKind::Integer);
            TypePtr at = checkExpr(c.args[0]);
            if (!isError(at) && !at->is(TypeKind::Char))
                error(c.args[0]->loc, "« ord » attend un Caractère, " + at->str() + " donné");
            return T(TypeKind::Integer);
        }

        if (n == "estchiffre" || n == "estlettre") {
            c.builtin = (n == "estchiffre") ? BuiltinKind::IsDigit : BuiltinKind::IsAlpha;
            if (!checkExactArity(1)) return T(TypeKind::Boolean);
            TypePtr at = checkExpr(c.args[0]);
            if (!isError(at) && !at->is(TypeKind::Char))
                error(c.args[0]->loc, "« " + c.name + " » attend un Caractère, " + at->str() + " donné");
            return T(TypeKind::Boolean);
        }

        if (n == "chr") {
            c.builtin = BuiltinKind::Chr;
            if (!checkExactArity(1)) return T(TypeKind::Char);
            TypePtr at = checkExpr(c.args[0]);
            if (!isError(at) && !at->is(TypeKind::Integer))
                error(c.args[0]->loc, "« chr » attend un Entier, " + at->str() + " donné");
            return T(TypeKind::Char);
        }

        if (n == "majus" || n == "minus") {
            bool up = (n == "majus");
            if (!checkExactArity(1)) return T(TypeKind::String);
            TypePtr at = checkExpr(c.args[0]);
            if (isError(at)) return T(TypeKind::Error);
            if (at->is(TypeKind::Char)) {
                c.builtin = up ? BuiltinKind::UpperChar : BuiltinKind::LowerChar;
                return T(TypeKind::Char);
            }
            if (at->is(TypeKind::String)) {
                c.builtin = up ? BuiltinKind::UpperStr : BuiltinKind::LowerStr;
                return T(TypeKind::String);
            }
            error(c.args[0]->loc, "« " + c.name + " » attend un Caractère ou une Chaîne, " + at->str() + " donné");
            return T(TypeKind::Error);
        }

        if (n == "concat" || n == "pos") {
            bool isCat = (n == "concat");
            c.builtin = isCat ? BuiltinKind::Concat : BuiltinKind::Pos;
            TypePtr ret = isCat ? T(TypeKind::String) : T(TypeKind::Integer);
            if (!checkExactArity(2)) return ret;
            for (size_t k = 0; k < 2; ++k) {
                TypePtr at = checkExpr(c.args[k]);
                if (!isError(at) && !at->is(TypeKind::String))
                    error(c.args[k]->loc, "argument " + std::to_string(k + 1) + " de « " + c.name +
                                          " » : Chaîne attendue, " + at->str() + " donné");
            }
            return ret;
        }

        if (n == "sous_chaine" || n == "souschaine" || n == "effacer") {
            c.builtin = (n == "effacer") ? BuiltinKind::Erase : BuiltinKind::SubStr;
            if (!checkExactArity(3)) return T(TypeKind::String);
            TypePtr t0 = checkExpr(c.args[0]);
            if (!isError(t0) && !t0->is(TypeKind::String))
                error(c.args[0]->loc, "argument 1 de « " + c.name + " » : Chaîne attendue, " + t0->str() + " donné");
            for (size_t k = 1; k < 3; ++k) {
                TypePtr tk = checkExpr(c.args[k]);
                if (!isError(tk) && !tk->is(TypeKind::Integer))
                    error(c.args[k]->loc, "argument " + std::to_string(k + 1) + " de « " + c.name +
                                          " » : Entier attendu, " + tk->str() + " donné");
            }
            return T(TypeKind::String);
        }

        if (n == "inserer") {
            c.builtin = BuiltinKind::Insert;
            if (!checkExactArity(3)) return T(TypeKind::String);
            for (size_t k = 0; k < 2; ++k) {
                TypePtr tk = checkExpr(c.args[k]);
                if (!isError(tk) && !tk->is(TypeKind::String))
                    error(c.args[k]->loc, "argument " + std::to_string(k + 1) + " de « " + c.name +
                                          " » : Chaîne attendue, " + tk->str() + " donné");
            }
            TypePtr t2 = checkExpr(c.args[2]);
            if (!isError(t2) && !t2->is(TypeKind::Integer))
                error(c.args[2]->loc, "argument 3 de « " + c.name + " » : Entier attendu, " + t2->str() + " donné");
            return T(TypeKind::String);
        }

        if (n == "car") {
            c.builtin = BuiltinKind::StrAt;
            if (!checkExactArity(2)) return T(TypeKind::Char);
            TypePtr t0 = checkExpr(c.args[0]);
            if (!isError(t0) && !t0->is(TypeKind::String))
                error(c.args[0]->loc, "argument 1 de « " + c.name + " » : Chaîne attendue, " + t0->str() + " donné");
            TypePtr t1 = checkExpr(c.args[1]);
            if (!isError(t1) && !t1->is(TypeKind::Integer))
                error(c.args[1]->loc, "argument 2 de « " + c.name + " » : Entier attendu, " + t1->str() + " donné");
            return T(TypeKind::Char);
        }

        if (n == "convch") {
            if (!checkExactArity(1)) return T(TypeKind::String);
            TypePtr at = checkExpr(c.args[0]);
            if (isError(at)) return T(TypeKind::Error);
            if (at->is(TypeKind::Integer)) {
                c.builtin = BuiltinKind::IntToStr;
                return T(TypeKind::String);
            }
            if (at->is(TypeKind::Real)) {
                c.builtin = BuiltinKind::RealToStr;
                return T(TypeKind::String);
            }
            error(c.args[0]->loc, "« convch » attend un Entier ou un Réel, " + at->str() + " donné");
            return T(TypeKind::String);
        }

        error(c.loc, "fonction ou procédure « " + c.name + " » inconnue");
        for (auto& a : c.args) checkExpr(a);
        return T(TypeKind::Error);
    }
    Subprogram& sp = *it->second;
    c.callee = &sp;
    if (c.args.size() != sp.params.size()) {
        error(c.loc, "« " + c.name + " » attend " + std::to_string(sp.params.size()) +
                     " argument(s), " + std::to_string(c.args.size()) + " donné(s)");
        return sp.returnType;
    }
    for (size_t k = 0; k < c.args.size(); ++k) {
        VarDecl& p = *sp.params[k];
        TypePtr at = checkExpr(c.args[k]);
        if (isError(at)) continue;
        std::string where = "argument " + std::to_string(k + 1) + " de « " + c.name + " »";
        if (p.byRef || p.type->is(TypeKind::Array)) {
            // passed by address: needs a variable (or array element) of the parameter's exact type
            if (!isLValue(*c.args[k])) error(c.args[k]->loc, where + " : une variable est attendue");
            else if (c.args[k]->kind == ExprKind::Index &&
                     static_cast<const Index&>(*c.args[k]).base->type &&
                     static_cast<const Index&>(*c.args[k]).base->type->is(TypeKind::String))
                error(c.args[k]->loc, where + " : un caractère d'une Chaîne ne peut pas être passé par référence (Var)");
            else if (!sameType(*p.type, *at))
                error(c.args[k]->loc, where + " : " + p.type->str() + " attendu, " + at->str() + " donné");
        } else if (!assignable(*p.type, *at)) {
            error(c.args[k]->loc, where + " : " + p.type->str() + " attendu, " + at->str() + " donné");
        } else {
            coerce(c.args[k], *p.type);
        }
    }
    return sp.returnType;
}

} // namespace algo
