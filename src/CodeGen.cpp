#include "CodeGen.h"

#include <llvm/Config/llvm-config.h>
#include <llvm/IR/Verifier.h>

namespace algo {

using namespace llvm;

CodeGen::CodeGen(LLVMContext& c, const std::string& moduleName, const DataLayout& dl)
    : ctx(c), mod(std::make_unique<Module>(moduleName, c)), b(c) {
    mod->setDataLayout(dl);
}

// ------------------------------ types --------------------------------

llvm::Type* CodeGen::llvmType(const algo::Type& t) {
    switch (t.kind) {
        case TypeKind::Integer: return b.getInt64Ty();
        case TypeKind::Real: return b.getDoubleTy();
        case TypeKind::Boolean: return b.getInt1Ty();
        case TypeKind::Char: return b.getInt8Ty();
        case TypeKind::String: return b.getPtrTy(); // char* (NUL-terminated)
        case TypeKind::Array: return ArrayType::get(llvmType(*t.elem), t.length());
        default: return b.getVoidTy();
    }
}

// Var parameters and arrays are passed by address.
llvm::Type* CodeGen::paramType(const VarDecl& p) {
    return (p.byRef || p.type->is(TypeKind::Array)) ? b.getPtrTy() : llvmType(*p.type);
}

FunctionCallee CodeGen::runtime(const char* name, llvm::Type* ret,
                                std::vector<llvm::Type*> params,
                                bool noReturn) {
    auto fc = mod->getOrInsertFunction(name, FunctionType::get(ret, params, false));
    if (noReturn) cast<Function>(fc.getCallee())->addFnAttr(Attribute::NoReturn);
    return fc;
}

// ---------------------------- functions ------------------------------

std::unique_ptr<Module> CodeGen::generate(Program& prog) {
    for (auto& sp : prog.subprograms) declareSubprogram(*sp);
    for (auto& sp : prog.subprograms) defineSubprogram(*sp);
    defineMain(prog);
    if (verifyModule(*mod, &errs())) {
        errs() << "erreur interne : module LLVM invalide\n";
        return nullptr;
    }
    return std::move(mod);
}

void CodeGen::declareSubprogram(Subprogram& sp) {
    std::vector<llvm::Type*> params;
    for (auto& p : sp.params) params.push_back(paramType(*p));
    auto* fty = FunctionType::get(llvmType(*sp.returnType), params, false);
    // Prefix user names so "main", "printf"... never clash with C symbols.
    auto* fn = Function::Create(fty, Function::InternalLinkage, "algo_" + sp.name, *mod);
    for (size_t k = 0; k < sp.params.size(); ++k) fn->getArg(k)->setName(sp.params[k]->name);
    funcs[&sp] = fn;
}

AllocaInst* CodeGen::entryAlloca(llvm::Type* ty, const std::string& name) {
    // All allocas go to the entry block, so mem2reg can turn them into registers.
    IRBuilder<> tmp(&curFn->getEntryBlock(), curFn->getEntryBlock().begin());
    return tmp.CreateAlloca(ty, nullptr, name);
}

void CodeGen::allocLocal(const VarDecl& v) {
    llvm::Type* ty = llvmType(*v.type);
    AllocaInst* slot = entryAlloca(ty, v.name);
    if (v.type->is(TypeKind::Array)) {
        uint64_t bytes = mod->getDataLayout().getTypeAllocSize(ty);
        b.CreateMemSet(slot, b.getInt8(0), b.getInt64(bytes), slot->getAlign());
    } else {
        b.CreateStore(Constant::getNullValue(ty), slot); // every variable starts at 0 / "" / Faux
    }
    addr[&v] = slot;
}

void CodeGen::defineSubprogram(Subprogram& sp) {
    curFn = funcs[&sp];
    curSub = &sp;
    b.SetInsertPoint(BasicBlock::Create(ctx, "entree", curFn));
    for (size_t k = 0; k < sp.params.size(); ++k) {
        VarDecl& p = *sp.params[k];
        Argument* arg = curFn->getArg(k);
        if (p.byRef || p.type->is(TypeKind::Array)) {
            addr[&p] = arg; // already an address
        } else {
            AllocaInst* slot = entryAlloca(arg->getType(), p.name);
            b.CreateStore(arg, slot);
            addr[&p] = slot;
        }
    }
    for (auto& v : sp.locals) allocLocal(*v);
    genBlock(sp.body);
    finishFunction();
}

void CodeGen::defineMain(Program& prog) {
    auto* fty = FunctionType::get(b.getInt32Ty(), false);
    curFn = Function::Create(fty, Function::ExternalLinkage, "main", *mod);
    curSub = nullptr;
    b.SetInsertPoint(BasicBlock::Create(ctx, "entree", curFn));
    for (auto& v : prog.locals) allocLocal(*v);
    genBlock(prog.body);
    finishFunction();
}

void CodeGen::finishFunction() {
    if (terminated()) return;
    if (!curSub) b.CreateRet(b.getInt32(0)); // main
    else if (!curSub->isFunction()) b.CreateRetVoid();
    else {
        // A Fonction reached its end without "Retourner": runtime error.
        auto fn = runtime("algo_error_no_return", b.getVoidTy(),
                          {b.getPtrTy(), b.getInt32Ty()}, true);
#if LLVM_VERSION_MAJOR >= 20
        Value* fnName = b.CreateGlobalString(curSub->name);
#else
        Value* fnName = b.CreateGlobalStringPtr(curSub->name);
#endif
        b.CreateCall(fn, {fnName, b.getInt32(curSub->loc.line)});
        b.CreateUnreachable();
    }
}

BasicBlock* CodeGen::newBlock(const char* name) { return BasicBlock::Create(ctx, name, curFn); }
bool CodeGen::terminated() const {
    const BasicBlock* bb = b.GetInsertBlock();
    return !bb->empty() && bb->back().isTerminator();
}

// If `ok` is false at run time, call the runtime error function `fn` (never returns).
void CodeGen::runtimeCheck(Value* ok, const char* fn, std::vector<Value*> args) {
    BasicBlock* okBB = newBlock("verif.ok");
    BasicBlock* failBB = newBlock("verif.echec");
    b.CreateCondBr(ok, okBB, failBB);
    b.SetInsertPoint(failBB);
    std::vector<llvm::Type*> types;
    for (Value* a : args) types.push_back(a->getType());
    b.CreateCall(runtime(fn, b.getVoidTy(), types, true), args);
    b.CreateUnreachable();
    b.SetInsertPoint(okBB);
}

// ---------------------------- statements -----------------------------

void CodeGen::genBlock(const Block& block) {
    for (auto& s : block) genStmt(*s);
}

void CodeGen::genStmt(const Stmt& s) {
    switch (s.kind) {
        case StmtKind::Assign: {
            auto& a = static_cast<const Assign&>(s);
            Value* v = genExpr(*a.value);
            if (a.target->kind == ExprKind::Index) {
                const auto& ix = static_cast<const Index&>(*a.target);
                if (ix.base->type && ix.base->type->is(TypeKind::String)) {
                    Value* strSlot = genAddr(*ix.base);
                    Value* oldStr = b.CreateLoad(b.getPtrTy(), strSlot);
                    Value* idx = genExpr(*ix.index);
                    Value* updated = b.CreateCall(
                        runtime("algo_str_set", b.getPtrTy(),
                                {b.getPtrTy(), b.getInt64Ty(), b.getInt32Ty(), b.getInt32Ty()}),
                        {oldStr, idx, b.CreateZExt(v, b.getInt32Ty()), b.getInt32(a.loc.line)});
                    b.CreateStore(updated, strSlot);
                    return;
                }
            }
            b.CreateStore(v, genAddr(*a.target));
            return;
        }
        case StmtKind::If: return genIf(static_cast<const If&>(s));
        case StmtKind::While: return genWhile(static_cast<const While&>(s));
        case StmtKind::For: return genFor(static_cast<const For&>(s));
        case StmtKind::Repeat: return genRepeat(static_cast<const Repeat&>(s));
        case StmtKind::Write: return genWrite(static_cast<const Write&>(s));
        case StmtKind::Read: return genRead(static_cast<const Read&>(s));
        case StmtKind::Return: {
            auto& r = static_cast<const Return&>(s);
            if (r.value) b.CreateRet(genExpr(*r.value));
            else b.CreateRetVoid();
            b.SetInsertPoint(newBlock("apres.retourner")); // code after Retourner is dead
            return;
        }
        case StmtKind::CallStmt:
            genCall(static_cast<const Call&>(*static_cast<const CallStmt&>(s).call));
            return;
    }
}

// Si c1 Alors A SinonSi c2 Alors B Sinon C FinSi
// => test1 -> A | test2 -> B | C -> finsi
void CodeGen::genIf(const If& s) {
    BasicBlock* end = newBlock("finsi");
    for (auto& br : s.branches) {
        BasicBlock* then = newBlock("alors");
        BasicBlock* next = newBlock("sinon");
        b.CreateCondBr(genExpr(*br.cond), then, next);
        b.SetInsertPoint(then);
        genBlock(br.body);
        if (!terminated()) b.CreateBr(end);
        b.SetInsertPoint(next);
    }
    genBlock(s.elseBody);
    if (!terminated()) b.CreateBr(end);
    b.SetInsertPoint(end);
}

void CodeGen::genWhile(const While& s) {
    BasicBlock* cond = newBlock("tantque.cond");
    BasicBlock* body = newBlock("tantque.corps");
    BasicBlock* end = newBlock("fintantque");
    b.CreateBr(cond);
    b.SetInsertPoint(cond);
    b.CreateCondBr(genExpr(*s.cond), body, end);
    b.SetInsertPoint(body);
    genBlock(s.body);
    if (!terminated()) b.CreateBr(cond);
    b.SetInsertPoint(end);
}

// Pour i de a à b Pas p : bounds and step are evaluated once.
// p >= 0 loops while i <= b, p < 0 loops while i >= b.
void CodeGen::genFor(const For& s) {
    Value* var = genAddr(*s.var);
    Value* from = genExpr(*s.from);
    Value* to = genExpr(*s.to);
    Value* step = s.step ? genExpr(*s.step) : b.getInt64(1);
    b.CreateStore(from, var);

    BasicBlock* cond = newBlock("pour.cond");
    BasicBlock* body = newBlock("pour.corps");
    BasicBlock* end = newBlock("finpour");
    b.CreateBr(cond);

    b.SetInsertPoint(cond);
    Value* i = b.CreateLoad(b.getInt64Ty(), var, "i");
    Value* up = b.CreateICmpSGE(step, b.getInt64(0));
    Value* go = b.CreateSelect(up, b.CreateICmpSLE(i, to), b.CreateICmpSGE(i, to));
    b.CreateCondBr(go, body, end);

    b.SetInsertPoint(body);
    genBlock(s.body);
    if (!terminated()) {
        Value* cur = b.CreateLoad(b.getInt64Ty(), var);
        b.CreateStore(b.CreateAdd(cur, step), var);
        b.CreateBr(cond);
    }
    b.SetInsertPoint(end);
}

void CodeGen::genRepeat(const Repeat& s) {
    BasicBlock* body = newBlock("repeter");
    BasicBlock* end = newBlock("finrepeter");
    b.CreateBr(body);
    b.SetInsertPoint(body);
    genBlock(s.body);
    if (!terminated()) b.CreateCondBr(genExpr(*s.cond), end, body); // Jusqu'à c: stop when true
    b.SetInsertPoint(end);
}

void CodeGen::genWrite(const Write& s) {
    for (auto& a : s.args) {
        Value* v = genExpr(*a);
        switch (a->type->kind) {
            case TypeKind::Integer:
                b.CreateCall(runtime("algo_write_int", b.getVoidTy(), {b.getInt64Ty()}), {v});
                break;
            case TypeKind::Real:
                b.CreateCall(runtime("algo_write_real", b.getVoidTy(), {b.getDoubleTy()}), {v});
                break;
            case TypeKind::Boolean:
                b.CreateCall(runtime("algo_write_bool", b.getVoidTy(), {b.getInt32Ty()}),
                             {b.CreateZExt(v, b.getInt32Ty())});
                break;
            case TypeKind::Char:
                b.CreateCall(runtime("algo_write_char", b.getVoidTy(), {b.getInt32Ty()}),
                             {b.CreateZExt(v, b.getInt32Ty())});
                break;
            case TypeKind::String:
                b.CreateCall(runtime("algo_write_str", b.getVoidTy(), {b.getPtrTy()}), {v});
                break;
            default: break;
        }
    }
    b.CreateCall(runtime("algo_write_newline", b.getVoidTy(), {}));
}

void CodeGen::genRead(const Read& s) {
    for (auto& t : s.targets) {
        if (t->kind == ExprKind::Index) {
            const auto& ix = static_cast<const Index&>(*t);
            if (ix.base->type && ix.base->type->is(TypeKind::String)) {
                Value* strSlot = genAddr(*ix.base);
                Value* oldStr = b.CreateLoad(b.getPtrTy(), strSlot);
                Value* idx = genExpr(*ix.index);
                Value* ch32 = b.CreateCall(runtime("algo_read_char", b.getInt32Ty(), {}));
                Value* updated = b.CreateCall(
                    runtime("algo_str_set", b.getPtrTy(),
                            {b.getPtrTy(), b.getInt64Ty(), b.getInt32Ty(), b.getInt32Ty()}),
                    {oldStr, idx, ch32, b.getInt32(t->loc.line)});
                b.CreateStore(updated, strSlot);
                continue;
            }
        }
        Value* dst = genAddr(*t);
        Value* v = nullptr;
        switch (t->type->kind) {
            case TypeKind::Integer:
                v = b.CreateCall(runtime("algo_read_int", b.getInt64Ty(), {}));
                break;
            case TypeKind::Real:
                v = b.CreateCall(runtime("algo_read_real", b.getDoubleTy(), {}));
                break;
            case TypeKind::Boolean:
                v = b.CreateTrunc(b.CreateCall(runtime("algo_read_bool", b.getInt32Ty(), {})),
                                  b.getInt1Ty());
                break;
            case TypeKind::Char:
                v = b.CreateTrunc(b.CreateCall(runtime("algo_read_char", b.getInt32Ty(), {})),
                                  b.getInt8Ty());
                break;
            case TypeKind::String:
                v = b.CreateCall(runtime("algo_read_str", b.getPtrTy(), {}));
                break;
            default: continue;
        }
        b.CreateStore(v, dst);
    }
}

// ---------------------------- expressions ----------------------------

Value* CodeGen::genAddr(const Expr& e) {
    if (e.kind == ExprKind::VarRef) return addr.at(static_cast<const VarRef&>(e).decl);
    // t[i]: check lo <= i <= hi, then GEP to element (i - lo).
    auto& ix = static_cast<const Index&>(e);
    const algo::Type& at = *ix.base->type;
    Value* base = genAddr(*ix.base);
    Value* i = genExpr(*ix.index);
    Value* offset = b.CreateSub(i, b.getInt64(at.lo), "decalage");
    // One unsigned compare covers both i < lo and i > hi.
    Value* ok = b.CreateICmpULT(offset, b.getInt64(at.length()));
    runtimeCheck(ok, "algo_error_bounds",
                 {i, b.getInt64(at.lo), b.getInt64(at.hi), b.getInt32(e.loc.line)});
    return b.CreateInBoundsGEP(llvmType(at), base, {b.getInt64(0), offset}, "elem");
}

Value* CodeGen::genExpr(const Expr& e) {
    switch (e.kind) {
        case ExprKind::IntLit: return b.getInt64(static_cast<const IntLit&>(e).value);
        case ExprKind::RealLit: return ConstantFP::get(b.getDoubleTy(), static_cast<const RealLit&>(e).value);
        case ExprKind::BoolLit: return b.getInt1(static_cast<const BoolLit&>(e).value);
        case ExprKind::CharLit: return b.getInt8(static_cast<const CharLit&>(e).value);
        case ExprKind::StrLit:
#if LLVM_VERSION_MAJOR >= 20
            return b.CreateGlobalString(static_cast<const StrLit&>(e).value, "chaine");
#else
            return b.CreateGlobalStringPtr(static_cast<const StrLit&>(e).value, "chaine");
#endif
        case ExprKind::IntToReal:
            return b.CreateSIToFP(genExpr(*static_cast<const IntToReal&>(e).operand), b.getDoubleTy());
        case ExprKind::VarRef: {
            auto& v = static_cast<const VarRef&>(e);
            if (v.constant) return genExpr(*v.constant); // constants are inlined
            return b.CreateLoad(llvmType(*e.type), genAddr(e), v.name);
        }
        case ExprKind::Index: {
            const auto& ix = static_cast<const Index&>(e);
            if (ix.base->type && ix.base->type->is(TypeKind::String)) {
                Value* s = genExpr(*ix.base);
                Value* idx = genExpr(*ix.index);
                Value* ch32 = b.CreateCall(
                    runtime("algo_str_get", b.getInt32Ty(), {b.getPtrTy(), b.getInt64Ty(), b.getInt32Ty()}),
                    {s, idx, b.getInt32(e.loc.line)});
                return b.CreateTrunc(ch32, b.getInt8Ty());
            }
            return b.CreateLoad(llvmType(*e.type), genAddr(e));
        }
        case ExprKind::Unary: {
            auto& u = static_cast<const Unary&>(e);
            Value* v = genExpr(*u.operand);
            if (u.op == Op::Not) return b.CreateNot(v);
            return e.type->is(TypeKind::Real) ? b.CreateFNeg(v) : b.CreateNeg(v);
        }
        case ExprKind::Binary: return genBinary(static_cast<const Binary&>(e));
        case ExprKind::Call: return genCall(static_cast<const Call&>(e));
    }
    return nullptr;
}

Value* CodeGen::genBinary(const Binary& e) {
    switch (e.op) {
        case Op::And: case Op::Or: return genLogical(e);
        case Op::Eq: case Op::Ne: case Op::Lt: case Op::Le: case Op::Gt: case Op::Ge:
            return genCompare(e);
        default: break;
    }
    Value* l = genExpr(*e.lhs);
    Value* r = genExpr(*e.rhs);
    if (e.type->is(TypeKind::String)) // "a" + "b"
        return b.CreateCall(runtime("algo_str_concat", b.getPtrTy(), {b.getPtrTy(), b.getPtrTy()}), {l, r});
    bool real = e.type->is(TypeKind::Real);
    switch (e.op) {
        case Op::Add: return real ? b.CreateFAdd(l, r) : b.CreateAdd(l, r);
        case Op::Sub: return real ? b.CreateFSub(l, r) : b.CreateSub(l, r);
        case Op::Mul: return real ? b.CreateFMul(l, r) : b.CreateMul(l, r);
        case Op::Div: return b.CreateFDiv(l, r);
        case Op::IDiv:
        case Op::Mod:
            runtimeCheck(b.CreateICmpNE(r, b.getInt64(0)), "algo_error_div_zero",
                         {b.getInt32(e.loc.line)});
            return e.op == Op::IDiv ? b.CreateSDiv(l, r) : b.CreateSRem(l, r);
        default: return nullptr;
    }
}

// "a et b" / "a ou b" short-circuit: b is evaluated only when needed.
Value* CodeGen::genLogical(const Binary& e) {
    bool isAnd = e.op == Op::And;
    Value* l = genExpr(*e.lhs);
    BasicBlock* lhsEnd = b.GetInsertBlock();
    BasicBlock* rhsBB = newBlock(isAnd ? "et.droite" : "ou.droite");
    BasicBlock* end = newBlock(isAnd ? "et.fin" : "ou.fin");
    if (isAnd) b.CreateCondBr(l, rhsBB, end);
    else b.CreateCondBr(l, end, rhsBB);
    b.SetInsertPoint(rhsBB);
    Value* r = genExpr(*e.rhs);
    BasicBlock* rhsEnd = b.GetInsertBlock();
    b.CreateBr(end);
    b.SetInsertPoint(end);
    PHINode* phi = b.CreatePHI(b.getInt1Ty(), 2);
    phi->addIncoming(b.getInt1(!isAnd), lhsEnd); // Faux for "et", Vrai for "ou"
    phi->addIncoming(r, rhsEnd);
    return phi;
}

Value* CodeGen::genCompare(const Binary& e) {
    Value* l = genExpr(*e.lhs);
    Value* r = genExpr(*e.rhs);
    const algo::Type& t = *e.lhs->type;
    if (t.is(TypeKind::Real)) {
        static const CmpInst::Predicate P[] = {
            CmpInst::FCMP_OEQ, CmpInst::FCMP_UNE, CmpInst::FCMP_OLT,
            CmpInst::FCMP_OLE, CmpInst::FCMP_OGT, CmpInst::FCMP_OGE};
        return b.CreateFCmp(P[int(e.op) - int(Op::Eq)], l, r);
    }
    if (t.is(TypeKind::String)) { // compare strcmp(l, r) with 0
        l = b.CreateCall(runtime("algo_str_cmp", b.getInt32Ty(), {b.getPtrTy(), b.getPtrTy()}), {l, r});
        r = b.getInt32(0);
    }
    bool isUnsigned = t.is(TypeKind::Char) || t.is(TypeKind::Boolean);
    static const CmpInst::Predicate S[] = {
        CmpInst::ICMP_EQ, CmpInst::ICMP_NE, CmpInst::ICMP_SLT,
        CmpInst::ICMP_SLE, CmpInst::ICMP_SGT, CmpInst::ICMP_SGE};
    static const CmpInst::Predicate U[] = {
        CmpInst::ICMP_EQ, CmpInst::ICMP_NE, CmpInst::ICMP_ULT,
        CmpInst::ICMP_ULE, CmpInst::ICMP_UGT, CmpInst::ICMP_UGE};
    return b.CreateICmp((isUnsigned ? U : S)[int(e.op) - int(Op::Eq)], l, r);
}

Value* CodeGen::genCall(const Call& c) {
    if (!c.callee) {
        llvm::Type* i64 = b.getInt64Ty();
        llvm::Type* i32 = b.getInt32Ty();
        llvm::Type* i8 = b.getInt8Ty();
        llvm::Type* f64 = b.getDoubleTy();
        llvm::Type* ptr = b.getPtrTy();
        auto arg0 = [&]() { return genExpr(*c.args[0]); };
        switch (c.builtin) {
            case BuiltinKind::Long:
                return b.CreateCall(runtime("algo_str_len", i64, {ptr}), {arg0()});
            case BuiltinKind::ArrayLen:
                return b.getInt64(c.args[0]->type->length());
            case BuiltinKind::AbsInt:
                return b.CreateCall(runtime("algo_abs_int", i64, {i64}), {arg0()});
            case BuiltinKind::AbsReal:
                return b.CreateCall(runtime("algo_abs_real", f64, {f64}), {arg0()});
            case BuiltinKind::Sqrt:
                return b.CreateCall(runtime("algo_sqrt", f64, {f64}), {arg0()});
            case BuiltinKind::Pow:
                return b.CreateCall(runtime("algo_pow", f64, {f64, f64}), {genExpr(*c.args[0]), genExpr(*c.args[1])});
            case BuiltinKind::SqInt: {
                Value* v = arg0();
                return b.CreateMul(v, v);
            }
            case BuiltinKind::SqReal: {
                Value* v = arg0();
                return b.CreateFMul(v, v);
            }
            case BuiltinKind::Round:
                return b.CreateCall(runtime("algo_round", i64, {f64}), {arg0()});
            case BuiltinKind::Floor:
                return b.CreateCall(runtime("algo_floor", i64, {f64}), {arg0()});
            case BuiltinKind::Trunc:
                return b.CreateCall(runtime("algo_trunc", i64, {f64}), {arg0()});
            case BuiltinKind::MinNums:
            case BuiltinKind::MaxNums: {
                bool isMax = (c.builtin == BuiltinKind::MaxNums);
                bool isReal = c.type->is(TypeKind::Real);
                Value* acc = genExpr(*c.args[0]);
                for (size_t k = 1; k < c.args.size(); ++k) {
                    Value* rhs = genExpr(*c.args[k]);
                    Value* pickAcc = isReal
                        ? (isMax ? b.CreateFCmpOGT(acc, rhs) : b.CreateFCmpOLT(acc, rhs))
                        : (isMax ? b.CreateICmpSGT(acc, rhs) : b.CreateICmpSLT(acc, rhs));
                    acc = b.CreateSelect(pickAcc, acc, rhs);
                }
                return acc;
            }
            case BuiltinKind::MinArrayInt:
                return b.CreateCall(runtime("algo_min_int_arr", i64, {ptr, i64}),
                                    {genAddr(*c.args[0]), b.getInt64(c.args[0]->type->length())});
            case BuiltinKind::MaxArrayInt:
                return b.CreateCall(runtime("algo_max_int_arr", i64, {ptr, i64}),
                                    {genAddr(*c.args[0]), b.getInt64(c.args[0]->type->length())});
            case BuiltinKind::MinArrayReal:
                return b.CreateCall(runtime("algo_min_real_arr", f64, {ptr, i64}),
                                    {genAddr(*c.args[0]), b.getInt64(c.args[0]->type->length())});
            case BuiltinKind::MaxArrayReal:
                return b.CreateCall(runtime("algo_max_real_arr", f64, {ptr, i64}),
                                    {genAddr(*c.args[0]), b.getInt64(c.args[0]->type->length())});
            case BuiltinKind::Rand1:
                return b.CreateCall(runtime("algo_rand_range", i64, {i64, i64}), {b.getInt64(0), arg0()});
            case BuiltinKind::Rand2:
                return b.CreateCall(runtime("algo_rand_range", i64, {i64, i64}), {genExpr(*c.args[0]), genExpr(*c.args[1])});
            case BuiltinKind::Sin:
                return b.CreateCall(runtime("algo_sin", f64, {f64}), {arg0()});
            case BuiltinKind::Cos:
                return b.CreateCall(runtime("algo_cos", f64, {f64}), {arg0()});
            case BuiltinKind::Tan:
                return b.CreateCall(runtime("algo_tan", f64, {f64}), {arg0()});
            case BuiltinKind::Exp:
                return b.CreateCall(runtime("algo_exp", f64, {f64}), {arg0()});
            case BuiltinKind::Ln:
                return b.CreateCall(runtime("algo_ln", f64, {f64}), {arg0()});
            case BuiltinKind::Ord:
                return b.CreateZExt(arg0(), i64);
            case BuiltinKind::Chr: {
                Value* v32 = b.CreateCall(runtime("algo_chr", i32, {i64}), {arg0()});
                return b.CreateTrunc(v32, i8);
            }
            case BuiltinKind::IsDigit: {
                Value* ext = b.CreateZExt(arg0(), i32);
                Value* res32 = b.CreateCall(runtime("algo_is_digit", i32, {i32}), {ext});
                return b.CreateICmpNE(res32, b.getInt32(0));
            }
            case BuiltinKind::IsAlpha: {
                Value* ext = b.CreateZExt(arg0(), i32);
                Value* res32 = b.CreateCall(runtime("algo_is_alpha", i32, {i32}), {ext});
                return b.CreateICmpNE(res32, b.getInt32(0));
            }
            case BuiltinKind::UpperChar: {
                Value* ext = b.CreateZExt(arg0(), i32);
                Value* res32 = b.CreateCall(runtime("algo_upper_char", i32, {i32}), {ext});
                return b.CreateTrunc(res32, i8);
            }
            case BuiltinKind::UpperStr:
                return b.CreateCall(runtime("algo_upper_str", ptr, {ptr}), {arg0()});
            case BuiltinKind::LowerChar: {
                Value* ext = b.CreateZExt(arg0(), i32);
                Value* res32 = b.CreateCall(runtime("algo_lower_char", i32, {i32}), {ext});
                return b.CreateTrunc(res32, i8);
            }
            case BuiltinKind::LowerStr:
                return b.CreateCall(runtime("algo_lower_str", ptr, {ptr}), {arg0()});
            case BuiltinKind::Concat:
                return b.CreateCall(runtime("algo_str_concat", ptr, {ptr, ptr}), {genExpr(*c.args[0]), genExpr(*c.args[1])});
            case BuiltinKind::Pos:
                return b.CreateCall(runtime("algo_str_pos", i64, {ptr, ptr}), {genExpr(*c.args[0]), genExpr(*c.args[1])});
            case BuiltinKind::SubStr:
                return b.CreateCall(runtime("algo_str_sub", ptr, {ptr, i64, i64}),
                                    {genExpr(*c.args[0]), genExpr(*c.args[1]), genExpr(*c.args[2])});
            case BuiltinKind::Erase:
                return b.CreateCall(runtime("algo_str_erase", ptr, {ptr, i64, i64}),
                                    {genExpr(*c.args[0]), genExpr(*c.args[1]), genExpr(*c.args[2])});
            case BuiltinKind::Insert:
                return b.CreateCall(runtime("algo_str_insert", ptr, {ptr, ptr, i64}),
                                    {genExpr(*c.args[0]), genExpr(*c.args[1]), genExpr(*c.args[2])});
            case BuiltinKind::StrAt: {
                Value* ch32 = b.CreateCall(runtime("algo_str_car", i32, {ptr, i64, i32}),
                                           {genExpr(*c.args[0]), genExpr(*c.args[1]), b.getInt32(c.loc.line)});
                return b.CreateTrunc(ch32, i8);
            }
            case BuiltinKind::IntToStr:
                return b.CreateCall(runtime("algo_int_to_str", ptr, {i64}), {arg0()});
            case BuiltinKind::RealToStr:
                return b.CreateCall(runtime("algo_real_to_str", ptr, {f64}), {arg0()});
            case BuiltinKind::IsNum: {
                Value* res32 = b.CreateCall(runtime("algo_is_num", i32, {ptr}), {arg0()});
                return b.CreateICmpNE(res32, b.getInt32(0));
            }
            case BuiltinKind::StrToReal:
                return b.CreateCall(runtime("algo_str_to_real", f64, {ptr}), {arg0()});
            case BuiltinKind::None:
                return b.getInt64(0);
        }
    }
    std::vector<Value*> args;
    for (size_t k = 0; k < c.args.size(); ++k) {
        const VarDecl& p = *c.callee->params[k];
        bool byAddress = p.byRef || p.type->is(TypeKind::Array);
        args.push_back(byAddress ? genAddr(*c.args[k]) : genExpr(*c.args[k]));
    }
    return b.CreateCall(funcs.at(c.callee), args);
}

} // namespace algo
