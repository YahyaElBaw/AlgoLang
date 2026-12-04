// CodeGen.h - lowers a checked AST to LLVM IR.
#pragma once
#include "AST.h"

#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/Module.h>

#include <map>
#include <memory>

namespace algo {

class CodeGen {
public:
    CodeGen(llvm::LLVMContext& ctx, const std::string& moduleName, const llvm::DataLayout& dl);
    std::unique_ptr<llvm::Module> generate(Program& prog);

private:
    llvm::LLVMContext& ctx;
    std::unique_ptr<llvm::Module> mod;
    llvm::IRBuilder<> b;

    std::map<const VarDecl*, llvm::Value*> addr; // where each variable lives
    std::map<const Subprogram*, llvm::Function*> funcs;
    llvm::Function* curFn = nullptr;
    const Subprogram* curSub = nullptr; // null in main

    // Types and runtime
    llvm::Type* llvmType(const Type& t);
    llvm::Type* paramType(const VarDecl& p);
    llvm::FunctionCallee runtime(const char* name, llvm::Type* ret,
                                 std::vector<llvm::Type*> params, bool noReturn = false);

    // Functions
    void declareSubprogram(Subprogram& sp);
    void defineSubprogram(Subprogram& sp);
    void defineMain(Program& prog);
    llvm::AllocaInst* entryAlloca(llvm::Type* ty, const std::string& name);
    void allocLocal(const VarDecl& v);
    void finishFunction();
    llvm::BasicBlock* newBlock(const char* name);
    bool terminated() const;

    // Statements
    void genBlock(const Block& block);
    void genStmt(const Stmt& s);
    void genIf(const If& s);
    void genWhile(const While& s);
    void genFor(const For& s);
    void genRepeat(const Repeat& s);
    void genWrite(const Write& s);
    void genRead(const Read& s);

    // Expressions
    llvm::Value* genExpr(const Expr& e);
    llvm::Value* genAddr(const Expr& e); // address of an l-value
    llvm::Value* genBinary(const Binary& e);
    llvm::Value* genLogical(const Binary& e);
    llvm::Value* genCompare(const Binary& e);
    llvm::Value* genCall(const Call& c);
    void runtimeCheck(llvm::Value* ok, const char* fn, std::vector<llvm::Value*> args);
};

} // namespace algo
