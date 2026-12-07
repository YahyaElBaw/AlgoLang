#include "sim/Interpreter.h"
#include "AST.h"
#include "Frontend.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

namespace algo::sim {

namespace {

struct SimError : public std::runtime_error {
    int code;
    explicit SimError(int c, const std::string& msg) : std::runtime_error(msg), code(c) {}
};

struct ReturnSignal {
    bool hasValue = false;
    struct ValuePtrHolder;
};

struct Cell;
using CellPtr = std::shared_ptr<Cell>;

struct Value {
    TypePtr type;
    long long iv = 0;
    double rv = 0.0;
    bool bv = false;
    char cv = '\0';
    std::string sv;
    long long lo = 0;
    std::vector<CellPtr> elems;
};

struct Cell {
    Value val;
};

struct ReturnException {
    bool hasValue = false;
    Value val;
};

Value defaultValue(const TypePtr& type) {
    Value v;
    v.type = type;
    if (!type) return v;
    switch (type->kind) {
        case TypeKind::Integer: v.iv = 0; break;
        case TypeKind::Real: v.rv = 0.0; break;
        case TypeKind::Boolean: v.bv = false; break;
        case TypeKind::Char: v.cv = '\0'; break;
        case TypeKind::String: v.sv.clear(); break;
        case TypeKind::Array: {
            v.lo = type->lo;
            long long count = type->hi - type->lo + 1;
            v.elems.reserve(static_cast<size_t>(count));
            for (long long k = 0; k < count; ++k) {
                auto c = std::make_shared<Cell>();
                c->val = defaultValue(type->elem);
                v.elems.push_back(std::move(c));
            }
            break;
        }
        default: break;
    }
    return v;
}

class StdinReader {
public:
    explicit StdinReader(std::string input) : data(std::move(input)) {}

    long long readInt() {
        std::string w = readWord("un Entier");
        char* end = nullptr;
        long long v = std::strtoll(w.c_str(), &end, 10);
        if (!end || *end != '\0') inputError("un Entier");
        return v;
    }

    double readReal() {
        std::string w = readWord("un Réel");
        for (char& c : w) {
            if (c == ',') c = '.';
        }
        char* end = nullptr;
        double v = std::strtod(w.c_str(), &end);
        if (!end || *end != '\0') inputError("un Réel");
        return v;
    }

    bool readBool() {
        std::string w = readWord("Vrai ou Faux");
        for (char& c : w) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (w == "vrai" || w == "1") return true;
        if (w == "faux" || w == "0") return false;
        inputError("Vrai ou Faux");
        return false;
    }

    char readChar() {
        skipSpaces();
        if (pos >= data.size()) inputError("un Caractère");
        return data[pos++];
    }

    std::string readStr() {
        skipSpaces();
        std::string out;
        while (pos < data.size() && data[pos] != '\n') {
            out.push_back(data[pos++]);
        }
        if (pos < data.size() && data[pos] == '\n') ++pos;
        if (!out.empty() && out.back() == '\r') out.pop_back();
        return out;
    }

private:
    std::string data;
    size_t pos = 0;

    [[noreturn]] void inputError(const char* expected) {
        throw SimError(1, std::string("erreur d'exécution : saisie invalide (") + expected + " attendu)");
    }

    void skipSpaces() {
        while (pos < data.size()) {
            char c = data[pos];
            if (c == ' ' || c == '\n' || c == '\t' || c == '\r') ++pos;
            else break;
        }
    }

    std::string readWord(const char* /*expected*/) {
        skipSpaces();
        if (pos >= data.size()) inputError("une valeur");
        std::string w;
        while (pos < data.size() && !std::isspace(static_cast<unsigned char>(data[pos]))) {
            w.push_back(data[pos++]);
        }
        return w;
    }
};

class Evaluator {
public:
    Evaluator(const Program& p, const std::string& stdinText, std::uint64_t limit)
        : prog(p), stdinReader(stdinText), maxSteps(limit) {}

    void run() {
        std::unordered_map<const VarDecl*, CellPtr> frame;
        for (const auto& v : prog.locals) {
            auto c = std::make_shared<Cell>();
            c->val = defaultValue(v->type);
            frame[v.get()] = std::move(c);
        }
        execBlock(prog.body, frame);
    }

    std::string outText() const { return out.str(); }
    std::uint64_t stepCount() const { return steps; }

private:
    const Program& prog;
    StdinReader stdinReader;
    std::ostringstream out;
    std::uint64_t steps = 0;
    std::uint64_t maxSteps;

    void tick() {
        if (++steps > maxSteps) {
            throw SimError(2, "erreur d'exécution : limite d'étapes atteinte (boucle infinie ?)");
        }
    }

    using Frame = std::unordered_map<const VarDecl*, CellPtr>;

    static std::vector<std::pair<size_t, size_t>> utf8Spans(const std::string& s) {
        std::vector<std::pair<size_t, size_t>> spans;
        for (size_t k = 0; k < s.size();) {
            size_t start = k++;
            while (k < s.size() && ((static_cast<unsigned char>(s[k]) & 0xC0) == 0x80)) ++k;
            spans.push_back({start, k - start});
        }
        return spans;
    }

    static char readAsciiCharAt0(const std::string& s, long long idx0, int line, const char* fnLabel) {
        auto spans = utf8Spans(s);
        long long len = static_cast<long long>(spans.size());
        if (idx0 < 0 || idx0 >= len) {
            if (fnLabel) {
                throw SimError(
                    2,
                    "erreur d'exécution (ligne " + std::to_string(line) +
                        ") : « " + std::string(fnLabel) + " » : la position " + std::to_string(idx0) +
                        " est hors de la chaîne [0.." + std::to_string(len - 1) + "]");
            }
            throw SimError(
                2,
                "erreur d'exécution (ligne " + std::to_string(line) +
                    ") : indice " + std::to_string(idx0) + " hors des bornes [0.." +
                    std::to_string(len - 1) + "]");
        }
        auto [off, cpLen] = spans[static_cast<size_t>(idx0)];
        unsigned char b0 = static_cast<unsigned char>(s[off]);
        if (cpLen != 1 || b0 >= 0x80) {
            if (fnLabel) {
                throw SimError(
                    2,
                    "erreur d'exécution (ligne " + std::to_string(line) +
                        ") : « " + std::string(fnLabel) + " » : le caractère " +
                        std::to_string(idx0) + " de la chaîne n'est pas ASCII");
            }
            throw SimError(
                2,
                "erreur d'exécution (ligne " + std::to_string(line) +
                    ") : le caractère " + std::to_string(idx0) + " de la chaîne n'est pas ASCII");
        }
        return static_cast<char>(b0);
    }

    static void setStringCharAt0(std::string& str, long long idx0, char ch, int line) {
        auto spans = utf8Spans(str);
        long long len = static_cast<long long>(spans.size());
        if (idx0 < 0 || idx0 >= len) {
            throw SimError(
                2,
                "erreur d'exécution (ligne " + std::to_string(line) +
                    ") : indice " + std::to_string(idx0) + " hors des bornes [0.." +
                    std::to_string(len - 1) + "]");
        }
        auto [off, cpLen] = spans[static_cast<size_t>(idx0)];
        str.replace(off, cpLen, 1, ch);
    }

    static std::string caseUtf8String(std::string s, bool toUpper) {
        for (size_t i = 0; i < s.size();) {
            unsigned char b0 = static_cast<unsigned char>(s[i]);
            if (b0 < 0x80) {
                if (toUpper && b0 >= 'a' && b0 <= 'z') s[i] = static_cast<char>(b0 - 'a' + 'A');
                else if (!toUpper && b0 >= 'A' && b0 <= 'Z') s[i] = static_cast<char>(b0 - 'A' + 'a');
                ++i;
            } else if (b0 == 0xC3 && i + 1 < s.size()) {
                unsigned char b1 = static_cast<unsigned char>(s[i + 1]);
                if (toUpper && ((b1 >= 0xA0 && b1 <= 0xB6) || (b1 >= 0xB8 && b1 <= 0xBE))) {
                    s[i + 1] = static_cast<char>(b1 - 0x20);
                } else if (!toUpper && ((b1 >= 0x80 && b1 <= 0x96) || (b1 >= 0x98 && b1 <= 0x9E))) {
                    s[i + 1] = static_cast<char>(b1 + 0x20);
                } else if (toUpper && b1 == 0xBF) {
                    s[i] = static_cast<char>(0xC5);
                    s[i + 1] = static_cast<char>(0xB8);
                }
                i += 2;
            } else if (b0 == 0xC5 && i + 1 < s.size()) {
                unsigned char b1 = static_cast<unsigned char>(s[i + 1]);
                if (toUpper && b1 == 0x93) s[i + 1] = static_cast<char>(0x92);
                else if (!toUpper && b1 == 0x92) s[i + 1] = static_cast<char>(0x93);
                else if (!toUpper && b1 == 0xB8) {
                    s[i] = static_cast<char>(0xC3);
                    s[i + 1] = static_cast<char>(0xBF);
                }
                i += 2;
            } else {
                ++i;
            }
        }
        return s;
    }

    CellPtr resolveLValue(const Expr& e, Frame& frame) {
        if (e.kind == ExprKind::VarRef) {
            const auto& vr = static_cast<const VarRef&>(e);
            auto it = frame.find(vr.decl);
            if (it == frame.end()) {
                throw SimError(2, "erreur interne : variable absente du cadre d'exécution");
            }
            return it->second;
        }
        if (e.kind == ExprKind::Index) {
            const auto& ix = static_cast<const Index&>(e);
            CellPtr baseCell = resolveLValue(*ix.base, frame);
            Value idxVal = evalExpr(*ix.index, frame);
            long long i = idxVal.iv;
            long long lo = baseCell->val.lo;
            long long hi = lo + static_cast<long long>(baseCell->val.elems.size()) - 1;
            if (i < lo || i > hi) {
                throw SimError(
                    2,
                    "erreur d'exécution (ligne " + std::to_string(ix.loc.line) +
                        ") : indice " + std::to_string(i) + " hors des bornes [" +
                        std::to_string(lo) + ".." + std::to_string(hi) + "]");
            }
            return baseCell->val.elems[static_cast<size_t>(i - lo)];
        }
        throw SimError(2, "erreur interne : lvalue invalide");
    }

    Value evalExpr(const Expr& e, Frame& frame) {
        tick();
        switch (e.kind) {
            case ExprKind::IntLit: {
                Value v;
                v.type = e.type;
                v.iv = static_cast<const IntLit&>(e).value;
                return v;
            }
            case ExprKind::RealLit: {
                Value v;
                v.type = e.type;
                v.rv = static_cast<const RealLit&>(e).value;
                return v;
            }
            case ExprKind::BoolLit: {
                Value v;
                v.type = e.type;
                v.bv = static_cast<const BoolLit&>(e).value;
                return v;
            }
            case ExprKind::CharLit: {
                Value v;
                v.type = e.type;
                v.cv = static_cast<const CharLit&>(e).value;
                return v;
            }
            case ExprKind::StrLit: {
                Value v;
                v.type = e.type;
                v.sv = static_cast<const StrLit&>(e).value;
                return v;
            }
            case ExprKind::VarRef: {
                const auto& vr = static_cast<const VarRef&>(e);
                if (vr.constant) return evalExpr(*vr.constant, frame);
                return resolveLValue(e, frame)->val;
            }
            case ExprKind::Index: {
                const auto& ix = static_cast<const Index&>(e);
                if (ix.base->type && ix.base->type->is(TypeKind::String)) {
                    std::string s = evalExpr(*ix.base, frame).sv;
                    long long idx0 = evalExpr(*ix.index, frame).iv;
                    Value res;
                    res.type = Type::get(TypeKind::Char);
                    res.cv = readAsciiCharAt0(s, idx0, ix.loc.line, nullptr);
                    return res;
                }
                return resolveLValue(e, frame)->val;
            }
            case ExprKind::IntToReal: {
                Value iv = evalExpr(*static_cast<const IntToReal&>(e).operand, frame);
                Value v;
                v.type = e.type;
                v.rv = static_cast<double>(iv.iv);
                return v;
            }
            case ExprKind::Unary: {
                const auto& u = static_cast<const Unary&>(e);
                Value v = evalExpr(*u.operand, frame);
                if (u.op == Op::Neg) {
                    if (v.type->is(TypeKind::Integer)) v.iv = -v.iv;
                    else v.rv = -v.rv;
                    return v;
                }
                v.bv = !v.bv;
                return v;
            }
            case ExprKind::Binary:
                return evalBinary(static_cast<const Binary&>(e), frame);
            case ExprKind::Call:
                return evalCall(static_cast<const Call&>(e), frame);
        }
        return {};
    }

    Value evalBinary(const Binary& b, Frame& frame) {
        if (b.op == Op::And) {
            Value lv = evalExpr(*b.lhs, frame);
            Value res;
            res.type = b.type;
            res.bv = lv.bv ? evalExpr(*b.rhs, frame).bv : false;
            return res;
        }
        if (b.op == Op::Or) {
            Value lv = evalExpr(*b.lhs, frame);
            Value res;
            res.type = b.type;
            res.bv = lv.bv ? true : evalExpr(*b.rhs, frame).bv;
            return res;
        }

        Value lv = evalExpr(*b.lhs, frame);
        Value rv = evalExpr(*b.rhs, frame);
        Value res;
        res.type = b.type;

        if (b.op == Op::Add && b.lhs->type->is(TypeKind::String)) {
            res.sv = lv.sv + rv.sv;
            return res;
        }

        if (b.op == Op::IDiv || b.op == Op::Mod) {
            if (rv.iv == 0) {
                throw SimError(2, "erreur d'exécution (ligne " + std::to_string(b.loc.line) + ") : division par zéro");
            }
            res.iv = (b.op == Op::IDiv) ? (lv.iv / rv.iv) : (lv.iv % rv.iv);
            return res;
        }

        if (b.op == Op::Div) {
            double ln = lv.type->is(TypeKind::Integer) ? static_cast<double>(lv.iv) : lv.rv;
            double rn = rv.type->is(TypeKind::Integer) ? static_cast<double>(rv.iv) : rv.rv;
            res.rv = ln / rn;
            return res;
        }

        if (b.lhs->type->is(TypeKind::String)) {
            int cmp = lv.sv.compare(rv.sv);
            switch (b.op) {
                case Op::Eq: res.bv = (cmp == 0); break;
                case Op::Ne: res.bv = (cmp != 0); break;
                case Op::Lt: res.bv = (cmp < 0); break;
                case Op::Le: res.bv = (cmp <= 0); break;
                case Op::Gt: res.bv = (cmp > 0); break;
                case Op::Ge: res.bv = (cmp >= 0); break;
                default: break;
            }
            return res;
        }

        if (b.lhs->type->is(TypeKind::Boolean)) {
            res.bv = (b.op == Op::Eq) ? (lv.bv == rv.bv) : (lv.bv != rv.bv);
            return res;
        }

        if (b.lhs->type->is(TypeKind::Char)) {
            switch (b.op) {
                case Op::Eq: res.bv = (lv.cv == rv.cv); break;
                case Op::Ne: res.bv = (lv.cv != rv.cv); break;
                case Op::Lt: res.bv = (lv.cv < rv.cv); break;
                case Op::Le: res.bv = (lv.cv <= rv.cv); break;
                case Op::Gt: res.bv = (lv.cv > rv.cv); break;
                case Op::Ge: res.bv = (lv.cv >= rv.cv); break;
                default: break;
            }
            return res;
        }

        if (b.lhs->type->is(TypeKind::Real) || b.rhs->type->is(TypeKind::Real)) {
            double ln = lv.type->is(TypeKind::Integer) ? static_cast<double>(lv.iv) : lv.rv;
            double rn = rv.type->is(TypeKind::Integer) ? static_cast<double>(rv.iv) : rv.rv;
            switch (b.op) {
                case Op::Add: res.rv = ln + rn; break;
                case Op::Sub: res.rv = ln - rn; break;
                case Op::Mul: res.rv = ln * rn; break;
                case Op::Eq: res.bv = (ln == rn); break;
                case Op::Ne: res.bv = (ln != rn); break;
                case Op::Lt: res.bv = (ln < rn); break;
                case Op::Le: res.bv = (ln <= rn); break;
                case Op::Gt: res.bv = (ln > rn); break;
                case Op::Ge: res.bv = (ln >= rn); break;
                default: break;
            }
            return res;
        }

        // Integer arithmetic & comparisons
        switch (b.op) {
            case Op::Add: res.iv = lv.iv + rv.iv; break;
            case Op::Sub: res.iv = lv.iv - rv.iv; break;
            case Op::Mul: res.iv = lv.iv * rv.iv; break;
            case Op::Eq: res.bv = (lv.iv == rv.iv); break;
            case Op::Ne: res.bv = (lv.iv != rv.iv); break;
            case Op::Lt: res.bv = (lv.iv < rv.iv); break;
            case Op::Le: res.bv = (lv.iv <= rv.iv); break;
            case Op::Gt: res.bv = (lv.iv > rv.iv); break;
            case Op::Ge: res.bv = (lv.iv >= rv.iv); break;
            default: break;
        }
        return res;
    }

    Value evalCall(const Call& c, Frame& frame) {
        if (!c.callee) {
            auto makeInt = [](long long v) {
                Value r;
                r.type = Type::get(TypeKind::Integer);
                r.iv = v;
                return r;
            };
            auto makeReal = [](double v) {
                Value r;
                r.type = Type::get(TypeKind::Real);
                r.rv = v;
                return r;
            };
            auto makeBool = [](bool v) {
                Value r;
                r.type = Type::get(TypeKind::Boolean);
                r.bv = v;
                return r;
            };
            auto makeChar = [](char v) {
                Value r;
                r.type = Type::get(TypeKind::Char);
                r.cv = v;
                return r;
            };
            auto makeStr = [](std::string v) {
                Value r;
                r.type = Type::get(TypeKind::String);
                r.sv = std::move(v);
                return r;
            };
            auto parseNumStr = [](const std::string& raw, double& outVal) -> bool {
                size_t a = 0;
                while (a < raw.size() && std::isspace(static_cast<unsigned char>(raw[a]))) ++a;
                size_t b = raw.size();
                while (b > a && std::isspace(static_cast<unsigned char>(raw[b - 1]))) --b;
                if (a >= b) return false;
                std::string norm = raw.substr(a, b - a);
                for (char& ch : norm) if (ch == ',') ch = '.';
                char* end = nullptr;
                double v = std::strtod(norm.c_str(), &end);
                if (end != norm.c_str() + norm.size()) return false;
                outVal = v;
                return true;
            };

            switch (c.builtin) {
                case BuiltinKind::Long: {
                    Value arg = evalExpr(*c.args[0], frame);
                    return makeInt(static_cast<long long>(utf8Spans(arg.sv).size()));
                }
                case BuiltinKind::ArrayLen:
                    return makeInt(c.args[0]->type->length());
                case BuiltinKind::AbsInt: {
                    long long v = evalExpr(*c.args[0], frame).iv;
                    return makeInt(v < 0 ? -v : v);
                }
                case BuiltinKind::AbsReal:
                    return makeReal(std::fabs(evalExpr(*c.args[0], frame).rv));
                case BuiltinKind::Sqrt: {
                    double x = evalExpr(*c.args[0], frame).rv;
                    if (x < 0.0) {
                        throw SimError(2, "erreur d'exécution : racine carrée d'un nombre négatif\n");
                    }
                    return makeReal(std::sqrt(x));
                }
                case BuiltinKind::Pow: {
                    double x = evalExpr(*c.args[0], frame).rv;
                    double y = evalExpr(*c.args[1], frame).rv;
                    if (x == 0.0 && y < 0.0) {
                        throw SimError(2, "erreur d'exécution : « Puissance » : division par zéro\n");
                    }
                    return makeReal(std::pow(x, y));
                }
                case BuiltinKind::SqInt: {
                    long long v = evalExpr(*c.args[0], frame).iv;
                    return makeInt(v * v);
                }
                case BuiltinKind::SqReal: {
                    double v = evalExpr(*c.args[0], frame).rv;
                    return makeReal(v * v);
                }
                case BuiltinKind::Round:
                    return makeInt(static_cast<long long>(std::llround(evalExpr(*c.args[0], frame).rv)));
                case BuiltinKind::Floor:
                    return makeInt(static_cast<long long>(std::floor(evalExpr(*c.args[0], frame).rv)));
                case BuiltinKind::Trunc:
                    return makeInt(static_cast<long long>(std::trunc(evalExpr(*c.args[0], frame).rv)));
                case BuiltinKind::MinNums:
                case BuiltinKind::MaxNums: {
                    bool isMax = (c.builtin == BuiltinKind::MaxNums);
                    if (c.type->is(TypeKind::Real)) {
                        double best = evalExpr(*c.args[0], frame).rv;
                        for (size_t k = 1; k < c.args.size(); ++k) {
                            double rhs = evalExpr(*c.args[k], frame).rv;
                            if (isMax ? (rhs > best) : (rhs < best)) best = rhs;
                        }
                        return makeReal(best);
                    }
                    long long best = evalExpr(*c.args[0], frame).iv;
                    for (size_t k = 1; k < c.args.size(); ++k) {
                        long long rhs = evalExpr(*c.args[k], frame).iv;
                        if (isMax ? (rhs > best) : (rhs < best)) best = rhs;
                    }
                    return makeInt(best);
                }
                case BuiltinKind::MinArrayInt:
                case BuiltinKind::MaxArrayInt: {
                    bool isMax = (c.builtin == BuiltinKind::MaxArrayInt);
                    CellPtr arr = resolveLValue(*c.args[0], frame);
                    long long best = arr->val.elems[0]->val.iv;
                    for (size_t k = 1; k < arr->val.elems.size(); ++k) {
                        long long v = arr->val.elems[k]->val.iv;
                        if (isMax ? (v > best) : (v < best)) best = v;
                    }
                    return makeInt(best);
                }
                case BuiltinKind::MinArrayReal:
                case BuiltinKind::MaxArrayReal: {
                    bool isMax = (c.builtin == BuiltinKind::MaxArrayReal);
                    CellPtr arr = resolveLValue(*c.args[0], frame);
                    double best = arr->val.elems[0]->val.rv;
                    for (size_t k = 1; k < arr->val.elems.size(); ++k) {
                        double v = arr->val.elems[k]->val.rv;
                        if (isMax ? (v > best) : (v < best)) best = v;
                    }
                    return makeReal(best);
                }
                case BuiltinKind::Rand1:
                case BuiltinKind::Rand2: {
                    long long lo = (c.builtin == BuiltinKind::Rand1) ? 0 : evalExpr(*c.args[0], frame).iv;
                    long long hi = (c.builtin == BuiltinKind::Rand1) ? evalExpr(*c.args[0], frame).iv : evalExpr(*c.args[1], frame).iv;
                    if (lo > hi) {
                        throw SimError(2, "erreur d'exécution : bornes aléa [" +
                                          std::to_string(lo) + ".." + std::to_string(hi) + "] invalides\n");
                    }
                    static bool seeded = false;
                    if (!seeded) {
                        std::srand(static_cast<unsigned>(std::time(nullptr)));
                        seeded = true;
                    }
                    unsigned long long span = static_cast<unsigned long long>(hi - lo) + 1ULL;
                    unsigned long long r = (static_cast<unsigned long long>(std::rand() & 0x7FFF) << 30) |
                                           (static_cast<unsigned long long>(std::rand() & 0x7FFF) << 15) |
                                           static_cast<unsigned long long>(std::rand() & 0x7FFF);
                    return makeInt(lo + static_cast<long long>(r % span));
                }
                case BuiltinKind::Sin:
                    return makeReal(std::sin(evalExpr(*c.args[0], frame).rv));
                case BuiltinKind::Cos:
                    return makeReal(std::cos(evalExpr(*c.args[0], frame).rv));
                case BuiltinKind::Tan:
                    return makeReal(std::tan(evalExpr(*c.args[0], frame).rv));
                case BuiltinKind::Exp:
                    return makeReal(std::exp(evalExpr(*c.args[0], frame).rv));
                case BuiltinKind::Ln: {
                    double x = evalExpr(*c.args[0], frame).rv;
                    if (x <= 0.0) {
                        throw SimError(2, "erreur d'exécution : logarithme d'un nombre négatif ou nul\n");
                    }
                    return makeReal(std::log(x));
                }
                case BuiltinKind::Ord:
                    return makeInt(static_cast<unsigned char>(evalExpr(*c.args[0], frame).cv));
                case BuiltinKind::Chr: {
                    long long code = evalExpr(*c.args[0], frame).iv;
                    if (code < 0 || code > 127) {
                        throw SimError(2, "erreur d'exécution : code ASCII " + std::to_string(code) + " hors [0..127]\n");
                    }
                    return makeChar(static_cast<char>(code));
                }
                case BuiltinKind::IsDigit: {
                    char ch = evalExpr(*c.args[0], frame).cv;
                    return makeBool(ch >= '0' && ch <= '9');
                }
                case BuiltinKind::IsAlpha: {
                    char ch = evalExpr(*c.args[0], frame).cv;
                    return makeBool((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z'));
                }
                case BuiltinKind::UpperChar: {
                    char ch = evalExpr(*c.args[0], frame).cv;
                    if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
                    return makeChar(ch);
                }
                case BuiltinKind::LowerChar: {
                    char ch = evalExpr(*c.args[0], frame).cv;
                    if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
                    return makeChar(ch);
                }
                case BuiltinKind::UpperStr:
                    return makeStr(caseUtf8String(evalExpr(*c.args[0], frame).sv, true));
                case BuiltinKind::LowerStr:
                    return makeStr(caseUtf8String(evalExpr(*c.args[0], frame).sv, false));
                case BuiltinKind::Concat: {
                    std::string a = evalExpr(*c.args[0], frame).sv;
                    std::string b = evalExpr(*c.args[1], frame).sv;
                    return makeStr(a + b);
                }
                case BuiltinKind::Pos: {
                    std::string sub = evalExpr(*c.args[0], frame).sv;
                    std::string s = evalExpr(*c.args[1], frame).sv;
                    if (sub.empty()) return makeInt(0);
                    size_t bytePos = s.find(sub);
                    if (bytePos == std::string::npos) return makeInt(-1);
                    long long idx0 = 0;
                    for (size_t i = 0; i < bytePos; ++i) {
                        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) ++idx0;
                    }
                    return makeInt(idx0);
                }
                case BuiltinKind::SubStr: {
                    std::string s = evalExpr(*c.args[0], frame).sv;
                    long long start0 = evalExpr(*c.args[1], frame).iv;
                    long long count = evalExpr(*c.args[2], frame).iv;
                    if (start0 < 0) {
                        throw SimError(2, "erreur d'exécution : « SousChaîne » : la position doit être >= 0\n");
                    }
                    auto spans = utf8Spans(s);
                    long long len = static_cast<long long>(spans.size());
                    if (count <= 0 || start0 >= len) return makeStr("");
                    long long endChar = std::min(len, start0 + count);
                    size_t b0 = spans[static_cast<size_t>(start0)].first;
                    size_t b1 = (endChar >= len) ? s.size() : spans[static_cast<size_t>(endChar)].first;
                    return makeStr(s.substr(b0, b1 - b0));
                }
                case BuiltinKind::Erase: {
                    std::string s = evalExpr(*c.args[0], frame).sv;
                    long long start0 = evalExpr(*c.args[1], frame).iv;
                    long long count = evalExpr(*c.args[2], frame).iv;
                    if (start0 < 0) {
                        throw SimError(2, "erreur d'exécution : « Effacer » : la position doit être >= 0\n");
                    }
                    auto spans = utf8Spans(s);
                    long long len = static_cast<long long>(spans.size());
                    if (count <= 0 || start0 >= len) return makeStr(std::move(s));
                    long long endChar = std::min(len, start0 + count);
                    size_t b0 = spans[static_cast<size_t>(start0)].first;
                    size_t b1 = (endChar >= len) ? s.size() : spans[static_cast<size_t>(endChar)].first;
                    s.erase(b0, b1 - b0);
                    return makeStr(std::move(s));
                }
                case BuiltinKind::Insert: {
                    std::string s = evalExpr(*c.args[0], frame).sv;
                    std::string sub = evalExpr(*c.args[1], frame).sv;
                    long long pos0 = evalExpr(*c.args[2], frame).iv;
                    auto spans = utf8Spans(s);
                    long long len = static_cast<long long>(spans.size());
                    if (pos0 < 0 || pos0 > len) {
                        throw SimError(2, "erreur d'exécution : « Insérer » : position " + std::to_string(pos0) +
                                          " hors des bornes [0.." + std::to_string(len) + "]\n");
                    }
                    size_t at = (pos0 == len) ? s.size() : spans[static_cast<size_t>(pos0)].first;
                    s.insert(at, sub);
                    return makeStr(std::move(s));
                }
                case BuiltinKind::StrAt: {
                    std::string s = evalExpr(*c.args[0], frame).sv;
                    long long idx0 = evalExpr(*c.args[1], frame).iv;
                    return makeChar(readAsciiCharAt0(s, idx0, c.loc.line, "Car"));
                }
                case BuiltinKind::IntToStr:
                    return makeStr(std::to_string(evalExpr(*c.args[0], frame).iv));
                case BuiltinKind::RealToStr: {
                    char buf[64];
                    std::snprintf(buf, sizeof(buf), "%.15g", evalExpr(*c.args[0], frame).rv);
                    return makeStr(buf);
                }
                case BuiltinKind::IsNum: {
                    double v = 0.0;
                    return makeBool(parseNumStr(evalExpr(*c.args[0], frame).sv, v));
                }
                case BuiltinKind::StrToReal: {
                    std::string s = evalExpr(*c.args[0], frame).sv;
                    double v = 0.0;
                    if (!parseNumStr(s, v)) {
                        throw SimError(2, "erreur d'exécution : impossible de convertir « " + s + " » en nombre\n");
                    }
                    return makeReal(v);
                }
                case BuiltinKind::None:
                    throw SimError(2, "erreur interne : fonction prédéfinie inconnue\n");
            }
        }

        const Subprogram& sp = *c.callee;
        Frame subFrame;
        for (size_t k = 0; k < sp.params.size(); ++k) {
            const VarDecl* param = sp.params[k].get();
            if (param->byRef || param->type->is(TypeKind::Array)) {
                subFrame[param] = resolveLValue(*c.args[k], frame);
            } else {
                auto cell = std::make_shared<Cell>();
                cell->val = evalExpr(*c.args[k], frame);
                subFrame[param] = std::move(cell);
            }
        }
        for (const auto& lv : sp.locals) {
            auto cell = std::make_shared<Cell>();
            cell->val = defaultValue(lv->type);
            subFrame[lv.get()] = std::move(cell);
        }

        try {
            execBlock(sp.body, subFrame);
        } catch (ReturnException& ret) {
            return std::move(ret.val);
        }

        if (sp.isFunction()) {
            throw SimError(
                2,
                "erreur d'exécution : la fonction « " + sp.name + " » (ligne " +
                    std::to_string(sp.loc.line) + ") s'est terminée sans « Retourner »");
        }
        Value voidVal;
        voidVal.type = Type::get(TypeKind::Void);
        return voidVal;
    }

    void writeValue(const Value& v) {
        if (!v.type) return;
        switch (v.type->kind) {
            case TypeKind::Integer:
                out << v.iv;
                break;
            case TypeKind::Real: {
                char buf[64];
                std::snprintf(buf, sizeof(buf), "%.15g", v.rv);
                out << buf;
                break;
            }
            case TypeKind::Boolean:
                out << (v.bv ? "Vrai" : "Faux");
                break;
            case TypeKind::Char:
                out << v.cv;
                break;
            case TypeKind::String:
                out << v.sv;
                break;
            default:
                break;
        }
    }

    void execBlock(const Block& block, Frame& frame) {
        for (const auto& stmt : block) {
            execStmt(*stmt, frame);
        }
    }

    void execStmt(const Stmt& s, Frame& frame) {
        tick();
        switch (s.kind) {
            case StmtKind::Assign: {
                const auto& a = static_cast<const Assign&>(s);
                Value rhs = evalExpr(*a.value, frame);
                if (a.target->kind == ExprKind::Index) {
                    const auto& ix = static_cast<const Index&>(*a.target);
                    if (ix.base->type && ix.base->type->is(TypeKind::String)) {
                        CellPtr strCell = resolveLValue(*ix.base, frame);
                        long long idx0 = evalExpr(*ix.index, frame).iv;
                        setStringCharAt0(strCell->val.sv, idx0, rhs.cv, a.loc.line);
                        break;
                    }
                }
                CellPtr dst = resolveLValue(*a.target, frame);
                dst->val = std::move(rhs);
                break;
            }
            case StmtKind::If: {
                const auto& ifs = static_cast<const If&>(s);
                bool taken = false;
                for (const auto& br : ifs.branches) {
                    if (evalExpr(*br.cond, frame).bv) {
                        execBlock(br.body, frame);
                        taken = true;
                        break;
                    }
                }
                if (!taken) execBlock(ifs.elseBody, frame);
                break;
            }
            case StmtKind::While: {
                const auto& w = static_cast<const While&>(s);
                while (evalExpr(*w.cond, frame).bv) {
                    execBlock(w.body, frame);
                }
                break;
            }
            case StmtKind::For: {
                const auto& f = static_cast<const For&>(s);
                CellPtr counter = resolveLValue(*f.var, frame);
                long long start = evalExpr(*f.from, frame).iv;
                long long end = evalExpr(*f.to, frame).iv;
                long long step = f.step ? evalExpr(*f.step, frame).iv : 1;
                counter->val.iv = start;
                while (step >= 0 ? counter->val.iv <= end : counter->val.iv >= end) {
                    execBlock(f.body, frame);
                    counter->val.iv += step;
                    tick();
                }
                break;
            }
            case StmtKind::Repeat: {
                const auto& r = static_cast<const Repeat&>(s);
                do {
                    execBlock(r.body, frame);
                } while (!evalExpr(*r.cond, frame).bv);
                break;
            }
            case StmtKind::Write: {
                const auto& w = static_cast<const Write&>(s);
                for (const auto& arg : w.args) {
                    writeValue(evalExpr(*arg, frame));
                }
                out << '\n';
                break;
            }
            case StmtKind::Read: {
                const auto& rd = static_cast<const Read&>(s);
                for (const auto& target : rd.targets) {
                    if (target->kind == ExprKind::Index) {
                        const auto& ix = static_cast<const Index&>(*target);
                        if (ix.base->type && ix.base->type->is(TypeKind::String)) {
                            CellPtr strCell = resolveLValue(*ix.base, frame);
                            long long idx0 = evalExpr(*ix.index, frame).iv;
                            char ch = stdinReader.readChar();
                            setStringCharAt0(strCell->val.sv, idx0, ch, target->loc.line);
                            continue;
                        }
                    }
                    CellPtr dst = resolveLValue(*target, frame);
                    switch (dst->val.type->kind) {
                        case TypeKind::Integer: dst->val.iv = stdinReader.readInt(); break;
                        case TypeKind::Real: dst->val.rv = stdinReader.readReal(); break;
                        case TypeKind::Boolean: dst->val.bv = stdinReader.readBool(); break;
                        case TypeKind::Char: dst->val.cv = stdinReader.readChar(); break;
                        case TypeKind::String: dst->val.sv = stdinReader.readStr(); break;
                        default: break;
                    }
                }
                break;
            }
            case StmtKind::Return: {
                const auto& ret = static_cast<const Return&>(s);
                ReturnException ex;
                if (ret.value) {
                    ex.hasValue = true;
                    ex.val = evalExpr(*ret.value, frame);
                }
                throw ex;
            }
            case StmtKind::CallStmt: {
                const auto& cs = static_cast<const CallStmt&>(s);
                (void)evalCall(static_cast<const Call&>(*cs.call), frame);
                break;
            }
        }
    }
};

} // namespace

RunResult runSource(const std::string& filename,
                    const std::string& source,
                    const std::string& stdinText,
                    std::uint64_t maxSteps) {
    RunResult rr;
    AnalysisResult analysis = analyzeSource(filename, source, /*printErrors=*/false);
    if (!analysis.ok || !analysis.program) {
        rr.exitCode = 1;
        std::ostringstream errs;
        for (const Diagnostic& d : analysis.diagnostics) {
            errs << filename << ':' << d.loc.line << ':' << d.loc.col
                 << ": erreur : " << d.message << '\n';
        }
        rr.stderrText = errs.str();
        return rr;
    }

    Evaluator eval(*analysis.program, stdinText, maxSteps);
    try {
        eval.run();
        rr.exitCode = 0;
        rr.stdoutText = eval.outText();
        rr.stepsExecuted = eval.stepCount();
    } catch (const SimError& se) {
        rr.exitCode = se.code;
        rr.stdoutText = eval.outText();
        rr.stderrText = std::string(se.what()) + '\n';
        rr.stepsExecuted = eval.stepCount();
    }
    return rr;
}

} // namespace algo::sim
