// AST.h - types, expressions, statements and declarations of an Algo program.
#pragma once
#include "Diag.h"

#include <memory>
#include <string>
#include <vector>

namespace algo {

// ============================== Types ==============================

enum class TypeKind { Integer, Real, Boolean, Char, String, Array, Void, Error };

struct Type;
using TypePtr = std::shared_ptr<Type>;

struct Type {
    TypeKind kind;
    long long lo = 0, hi = 0; // array bounds, inclusive
    TypePtr elem;             // array element type

    explicit Type(TypeKind k) : kind(k) {}
    static TypePtr get(TypeKind k);
    static TypePtr array(long long lo, long long hi, TypePtr elem);

    bool is(TypeKind k) const { return kind == k; }
    bool isNumeric() const { return kind == TypeKind::Integer || kind == TypeKind::Real; }
    bool isScalar() const {
        return kind != TypeKind::Array && kind != TypeKind::Void && kind != TypeKind::Error;
    }
    long long length() const { return hi - lo + 1; }
    std::string str() const; // French name, for error messages
};

bool sameType(const Type& a, const Type& b);

// =========================== Expressions ===========================

struct VarDecl;
struct Subprogram;

enum class ExprKind {
    IntLit, RealLit, BoolLit, CharLit, StrLit,
    VarRef, Index, Unary, Binary, Call,
    IntToReal // implicit conversion, inserted by Sema
};

enum class Op {
    Add, Sub, Mul, Div, IDiv, Mod, // arithmetic
    Eq, Ne, Lt, Le, Gt, Ge,        // comparison
    And, Or, Not, Neg              // logic, unary minus
};

struct Expr {
    ExprKind kind;
    Loc loc;
    TypePtr type; // filled in by Sema
    Expr(ExprKind k, Loc l) : kind(k), loc(l) {}
    virtual ~Expr() = default;
};
using ExprPtr = std::unique_ptr<Expr>;

struct IntLit : Expr {
    long long value;
    IntLit(Loc l, long long v) : Expr(ExprKind::IntLit, l), value(v) {}
};
struct RealLit : Expr {
    double value;
    RealLit(Loc l, double v) : Expr(ExprKind::RealLit, l), value(v) {}
};
struct BoolLit : Expr {
    bool value;
    BoolLit(Loc l, bool v) : Expr(ExprKind::BoolLit, l), value(v) {}
};
struct CharLit : Expr {
    char value;
    CharLit(Loc l, char v) : Expr(ExprKind::CharLit, l), value(v) {}
};
struct StrLit : Expr {
    std::string value;
    StrLit(Loc l, std::string v) : Expr(ExprKind::StrLit, l), value(std::move(v)) {}
};
struct VarRef : Expr {
    std::string name;
    VarDecl* decl = nullptr;   // set by Sema when the name is a variable
    Expr* constant = nullptr;  // set by Sema when the name is a constant
    VarRef(Loc l, std::string n) : Expr(ExprKind::VarRef, l), name(std::move(n)) {}
};
struct Index : Expr {
    ExprPtr base, index;
    Index(Loc l, ExprPtr b, ExprPtr i)
        : Expr(ExprKind::Index, l), base(std::move(b)), index(std::move(i)) {}
};
struct Unary : Expr {
    Op op;
    ExprPtr operand;
    Unary(Loc l, Op o, ExprPtr e) : Expr(ExprKind::Unary, l), op(o), operand(std::move(e)) {}
};
struct Binary : Expr {
    Op op;
    ExprPtr lhs, rhs;
    Binary(Loc l, Op o, ExprPtr a, ExprPtr b)
        : Expr(ExprKind::Binary, l), op(o), lhs(std::move(a)), rhs(std::move(b)) {}
};
enum class BuiltinKind {
    None,
    Long,
    ArrayLen,
    AbsInt,
    AbsReal,
    Sqrt,
    Pow,
    SqInt,
    SqReal,
    Round,
    Floor,
    Trunc,
    MinNums,
    MaxNums,
    MinArrayInt,
    MaxArrayInt,
    MinArrayReal,
    MaxArrayReal,
    Rand1,
    Rand2,
    Sin,
    Cos,
    Tan,
    Exp,
    Ln,
    Ord,
    Chr,
    IsDigit,
    IsAlpha,
    UpperChar,
    UpperStr,
    LowerChar,
    LowerStr,
    Concat,
    Pos,
    SubStr,
    Erase,
    Insert,
    StrAt,
    IntToStr,
    RealToStr,
    IsNum,
    StrToReal,
};

struct Call : Expr {
    std::string name;
    std::vector<ExprPtr> args;
    Subprogram* callee = nullptr; // set by Sema
    BuiltinKind builtin = BuiltinKind::None; // set by Sema when built-in
    Call(Loc l, std::string n, std::vector<ExprPtr> a)
        : Expr(ExprKind::Call, l), name(std::move(n)), args(std::move(a)) {}
};
struct IntToReal : Expr {
    ExprPtr operand;
    IntToReal(ExprPtr e) : Expr(ExprKind::IntToReal, e->loc), operand(std::move(e)) {}
};

// =========================== Statements ============================

enum class StmtKind { Assign, If, While, For, Repeat, Write, Read, Return, CallStmt };

struct Stmt {
    StmtKind kind;
    Loc loc;
    Stmt(StmtKind k, Loc l) : kind(k), loc(l) {}
    virtual ~Stmt() = default;
};
using StmtPtr = std::unique_ptr<Stmt>;
using Block = std::vector<StmtPtr>;

struct Assign : Stmt {
    ExprPtr target, value;
    Assign(Loc l, ExprPtr t, ExprPtr v)
        : Stmt(StmtKind::Assign, l), target(std::move(t)), value(std::move(v)) {}
};
struct If : Stmt {
    struct Branch {
        ExprPtr cond;
        Block body;
    };
    std::vector<Branch> branches; // Si + each SinonSi
    Block elseBody;               // Sinon (may be empty)
    explicit If(Loc l) : Stmt(StmtKind::If, l) {}
};
struct While : Stmt {
    ExprPtr cond;
    Block body;
    explicit While(Loc l) : Stmt(StmtKind::While, l) {}
};
struct For : Stmt {
    ExprPtr var;            // a VarRef
    ExprPtr from, to, step; // step may be null (= 1)
    Block body;
    explicit For(Loc l) : Stmt(StmtKind::For, l) {}
};
struct Repeat : Stmt {
    Block body;
    ExprPtr cond; // loop ends when cond is true
    explicit Repeat(Loc l) : Stmt(StmtKind::Repeat, l) {}
};
struct Write : Stmt {
    std::vector<ExprPtr> args;
    explicit Write(Loc l) : Stmt(StmtKind::Write, l) {}
};
struct Read : Stmt {
    std::vector<ExprPtr> targets;
    explicit Read(Loc l) : Stmt(StmtKind::Read, l) {}
};
struct Return : Stmt {
    ExprPtr value; // null in a Procédure
    Return(Loc l, ExprPtr v) : Stmt(StmtKind::Return, l), value(std::move(v)) {}
};
struct CallStmt : Stmt {
    ExprPtr call; // a Call
    CallStmt(Loc l, ExprPtr c) : Stmt(StmtKind::CallStmt, l), call(std::move(c)) {}
};

// ========================== Declarations ===========================

struct VarDecl {
    std::string name;
    TypePtr type;
    Loc loc;
    bool isParam = false;
    bool byRef = false; // "Var" parameter
};
using VarDeclPtr = std::unique_ptr<VarDecl>;

struct ConstDecl {
    std::string name;
    ExprPtr value; // always a literal
    Loc loc;
};

struct Subprogram {
    std::string name;
    Loc loc;
    std::vector<VarDeclPtr> params;
    TypePtr returnType; // Void for a Procédure
    std::vector<VarDeclPtr> locals;
    Block body;
    bool isFunction() const { return !returnType->is(TypeKind::Void); }
};

struct Program {
    std::string name;
    std::vector<std::unique_ptr<ConstDecl>> consts;
    std::vector<std::unique_ptr<Subprogram>> subprograms;
    std::vector<VarDeclPtr> locals; // variables of the main algorithm
    Block body;
};

} // namespace algo
