// main.cpp - the algoc driver: source -> tokens -> AST -> checked AST -> IR -> object/exe or LLJIT.
#include "CodeGen.h"
#include "Frontend.h"
#include "lsp/Server.h"
#include "algo_rt.h"

#include <llvm/Config/llvm-config.h>
#if LLVM_VERSION_MAJOR >= 19
#include <llvm/ExecutionEngine/Orc/AbsoluteSymbols.h>
#else
#include <llvm/ExecutionEngine/Orc/Core.h>
#endif
#include <llvm/ExecutionEngine/Orc/LLJIT.h>
#include <llvm/ExecutionEngine/Orc/ThreadSafeModule.h>
#include <llvm/IR/LegacyPassManager.h>
#include <llvm/MC/TargetRegistry.h>
#include <llvm/Passes/PassBuilder.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/Path.h>
#include <llvm/Support/Program.h>
#include <llvm/Support/TargetSelect.h>
#include <llvm/Support/raw_ostream.h>
#include <llvm/Target/TargetMachine.h>
#include <llvm/Target/TargetOptions.h>
#include <llvm/TargetParser/Host.h>
#include <llvm/TargetParser/Triple.h>

#include <cctype>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#if defined(__GNUC__) && defined(__x86_64__)
extern "C" void ___chkstk_ms(void);
#endif
#endif

#ifndef ALGO_RUNTIME_LIB
#define ALGO_RUNTIME_LIB "libalgort.a"
#endif

using namespace llvm;

struct Options {
    std::string input, output;
    int optLevel = 2;
    bool emitLLVM = false;    // --emit-llvm : write textual IR (.ll)
    bool compileOnly = false; // -c : write an object file (.o), do not link
    bool runJIT = false;      // --run / -r : execute in-process via ORC LLJIT
    bool checkOnly = false;   // --check : lex + parse + sema only
    bool runLsp = false;      // --lsp : JSON-RPC language server over stdio
};

static void usage() {
    std::cerr << "usage : algoc fichier.algo [-o sortie] [-O0|-O1|-O2|-O3] [-c] [--emit-llvm] [--run] [--check] [--lsp]\n";
    std::exit(1);
}

static bool hasExeSuffix(const std::string& path) {
    if (path.size() < 4) return false;
    std::string ext = path.substr(path.size() - 4);
    for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return ext == ".exe";
}

static Options parseArgs(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "-o" && i + 1 < argc) o.output = argv[++i];
        else if (a.size() == 3 && a.rfind("-O", 0) == 0 && a[2] >= '0' && a[2] <= '3')
            o.optLevel = a[2] - '0';
        else if (a == "--emit-llvm") o.emitLLVM = true;
        else if (a == "-c") o.compileOnly = true;
        else if (a == "--run" || a == "-r") o.runJIT = true;
        else if (a == "--check") o.checkOnly = true;
        else if (a == "--lsp") o.runLsp = true;
        else if (!a.empty() && a[0] != '-' && o.input.empty()) o.input = a;
        else usage();
    }
    if (o.runLsp) return o;
    if (o.input.empty()) usage();
    if (o.runJIT || o.checkOnly) return o;
    if (o.output.empty()) {
        size_t dot = o.input.rfind('.');
        size_t sep = o.input.find_last_of("/\\");
        std::string stem = (dot != std::string::npos && (sep == std::string::npos || dot > sep))
                               ? o.input.substr(0, dot)
                               : o.input;
#ifdef _WIN32
        o.output = o.emitLLVM ? stem + ".ll" : o.compileOnly ? stem + ".o" : stem + ".exe";
#else
        o.output = o.emitLLVM ? stem + ".ll" : o.compileOnly ? stem + ".o" : stem;
#endif
    }
#ifdef _WIN32
    else if (!o.emitLLVM && !o.compileOnly && !hasExeSuffix(o.output)) {
        // Ensure native Windows executables always end in .exe
        o.output += ".exe";
    }
#endif
    return o;
}

static void optimize(Module& m, TargetMachine* tm, int level) {
    LoopAnalysisManager lam;
    FunctionAnalysisManager fam;
    CGSCCAnalysisManager cgam;
    ModuleAnalysisManager mam;
    PassBuilder pb(tm);
    pb.registerModuleAnalyses(mam);
    pb.registerCGSCCAnalyses(cgam);
    pb.registerFunctionAnalyses(fam);
    pb.registerLoopAnalyses(lam);
    pb.crossRegisterProxies(lam, fam, cgam, mam);
    static const OptimizationLevel levels[] = {
        OptimizationLevel::O0, OptimizationLevel::O1,
        OptimizationLevel::O2, OptimizationLevel::O3};
    ModulePassManager mpm = level == 0
                                 ? pb.buildO0DefaultPipeline(OptimizationLevel::O0)
                                 : pb.buildPerModuleDefaultPipeline(levels[level]);
    mpm.run(m, mam);
}

static bool emitObject(Module& m, TargetMachine* tm, const std::string& path) {
    std::error_code ec;
    raw_fd_ostream out(path, ec, sys::fs::OF_None);
    if (ec) {
        errs() << "algoc : impossible d'écrire " << path << " : " << ec.message() << "\n";
        return false;
    }
    legacy::PassManager pm;
    if (tm->addPassesToEmitFile(pm, out, nullptr, CodeGenFileType::ObjectFile)) {
        errs() << "algoc : la cible ne sait pas produire de fichier objet\n";
        return false;
    }
    pm.run(m);
    out.flush();
    return true;
}

static std::string findLinker(const char* argv0) {
    for (const char* name : {"cc", "gcc", "clang"}) {
        if (auto found = sys::findProgramByName(name)) return *found;
    }
    std::string self = sys::fs::getMainExecutable(argv0, reinterpret_cast<void*>(&findLinker));
    if (!self.empty()) {
        StringRef dir = sys::path::parent_path(self);
        for (const char* name : {"cc", "gcc", "clang"}) {
            if (auto found = sys::findProgramByName(name, {dir})) return *found;
        }
    }
#ifdef _WIN32
    for (const char* dir : {"C:/msys64/ucrt64/bin", "C:/msys64/mingw64/bin", "C:/msys64/clang64/bin"}) {
        for (const char* name : {"cc", "gcc", "clang"}) {
            if (auto found = sys::findProgramByName(name, {dir})) return *found;
        }
    }
#endif
    return {};
}

static std::string findRuntimeLib(const char* argv0) {
    std::string self = sys::fs::getMainExecutable(argv0, reinterpret_cast<void*>(&findRuntimeLib));
    if (!self.empty()) {
        StringRef dir = sys::path::parent_path(self);
        SmallString<256> sameDir(dir);
        sys::path::append(sameDir, "libalgort.a");
        if (sys::fs::exists(sameDir)) return std::string(sameDir);

        SmallString<256> libDir(sys::path::parent_path(dir));
        sys::path::append(libDir, "lib", "libalgort.a");
        if (sys::fs::exists(libDir)) return std::string(libDir);
    }
    if (sys::fs::exists(ALGO_RUNTIME_LIB)) return ALGO_RUNTIME_LIB;
    return ALGO_RUNTIME_LIB;
}

static bool link(const char* argv0, const std::string& obj, const std::string& exe) {
    std::string cc = findLinker(argv0);
    if (cc.empty()) {
        errs() << "algoc : éditeur de liens (cc / gcc / clang) introuvable\n";
        return false;
    }
    std::string rt = findRuntimeLib(argv0);
#ifdef _WIN32
    std::vector<StringRef> args = {cc, obj, rt, "-Wl,--stack,8388608", "-lm", "-o", exe};
#else
    std::vector<StringRef> args = {cc, obj, rt, "-lm", "-o", exe};
#endif
    return sys::ExecuteAndWait(cc, args) == 0;
}

static int runWithJIT(std::unique_ptr<Module> mod, std::unique_ptr<LLVMContext> ctx) {
    auto jitOrErr = orc::LLJITBuilder().create();
    if (!jitOrErr) {
        errs() << "algoc : impossible d'initialiser le JIT : "
               << toString(jitOrErr.takeError()) << "\n";
        return 1;
    }
    auto jit = std::move(*jitOrErr);

    orc::SymbolMap rtSyms;
    auto reg = [&](const char* name, auto* fn) {
        rtSyms[jit->mangleAndIntern(name)] = orc::ExecutorSymbolDef(
            orc::ExecutorAddr::fromPtr(fn), JITSymbolFlags::Exported | JITSymbolFlags::Callable);
    };
    reg("algo_write_int", &algo_write_int);
    reg("algo_write_real", &algo_write_real);
    reg("algo_write_bool", &algo_write_bool);
    reg("algo_write_char", &algo_write_char);
    reg("algo_write_str", &algo_write_str);
    reg("algo_write_newline", &algo_write_newline);
    reg("algo_read_int", &algo_read_int);
    reg("algo_read_real", &algo_read_real);
    reg("algo_read_bool", &algo_read_bool);
    reg("algo_read_char", &algo_read_char);
    reg("algo_read_str", &algo_read_str);
    reg("algo_str_concat", &algo_str_concat);
    reg("algo_str_len", &algo_str_len);
    reg("algo_str_cmp", &algo_str_cmp);
    reg("algo_abs_int", &algo_abs_int);
    reg("algo_abs_real", &algo_abs_real);
    reg("algo_sqrt", &algo_sqrt);
    reg("algo_pow", &algo_pow);
    reg("algo_round", &algo_round);
    reg("algo_floor", &algo_floor);
    reg("algo_trunc", &algo_trunc);
    reg("algo_min_int_arr", &algo_min_int_arr);
    reg("algo_max_int_arr", &algo_max_int_arr);
    reg("algo_min_real_arr", &algo_min_real_arr);
    reg("algo_max_real_arr", &algo_max_real_arr);
    reg("algo_rand_range", &algo_rand_range);
    reg("algo_sin", &algo_sin);
    reg("algo_cos", &algo_cos);
    reg("algo_tan", &algo_tan);
    reg("algo_exp", &algo_exp);
    reg("algo_ln", &algo_ln);
    reg("algo_chr", &algo_chr);
    reg("algo_is_digit", &algo_is_digit);
    reg("algo_is_alpha", &algo_is_alpha);
    reg("algo_upper_char", &algo_upper_char);
    reg("algo_lower_char", &algo_lower_char);
    reg("algo_upper_str", &algo_upper_str);
    reg("algo_lower_str", &algo_lower_str);
    reg("algo_str_pos", &algo_str_pos);
    reg("algo_str_sub", &algo_str_sub);
    reg("algo_str_erase", &algo_str_erase);
    reg("algo_str_insert", &algo_str_insert);
    reg("algo_str_get", &algo_str_get);
    reg("algo_str_car", &algo_str_car);
    reg("algo_str_set", &algo_str_set);
    reg("algo_int_to_str", &algo_int_to_str);
    reg("algo_real_to_str", &algo_real_to_str);
    reg("algo_is_num", &algo_is_num);
    reg("algo_str_to_real", &algo_str_to_real);
    reg("algo_error_bounds", &algo_error_bounds);
    reg("algo_error_div_zero", &algo_error_div_zero);
    reg("algo_error_no_return", &algo_error_no_return);
    reg("memset", static_cast<void* (*)(void*, int, size_t)>(&std::memset));
    reg("memcpy", static_cast<void* (*)(void*, const void*, size_t)>(&std::memcpy));
    reg("memmove", static_cast<void* (*)(void*, const void*, size_t)>(&std::memmove));
#if defined(_WIN32) && defined(__GNUC__) && defined(__x86_64__)
    reg("___chkstk_ms", &___chkstk_ms);
#endif

    if (auto err = jit->getMainJITDylib().define(orc::absoluteSymbols(std::move(rtSyms)))) {
        errs() << "algoc : erreur d'enregistrement du runtime JIT : "
               << toString(std::move(err)) << "\n";
        return 1;
    }

    if (Function* mainFn = mod->getFunction("main"))
        mainFn->setName("__algo_jit_main");

    if (auto err = jit->addIRModule(orc::ThreadSafeModule(std::move(mod), std::move(ctx)))) {
        errs() << "algoc : erreur de chargement JIT : " << toString(std::move(err)) << "\n";
        return 1;
    }

    auto mainSym = jit->lookup("__algo_jit_main");
    if (!mainSym) {
        errs() << "algoc : symbole main introuvable : " << toString(mainSym.takeError()) << "\n";
        return 1;
    }
    auto mainFn = mainSym->toPtr<int (*)()>();
    return mainFn();
}

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
    Options opt = parseArgs(argc, argv);
    if (opt.runLsp) {
        return algo::lsp::runServer();
    }

    // 1. Read the source file
    std::ifstream in(opt.input, std::ios::binary);
    if (!in) {
        std::cerr << "algoc : impossible d'ouvrir " << opt.input << "\n";
        return 1;
    }
    std::stringstream ss;
    ss << in.rdbuf();

    // 2. Front end: lex, parse, check (without exit(1) inside compiler passes)
    algo::AnalysisResult analysis = algo::analyzeSource(opt.input, ss.str(), /*printErrors=*/true);
    if (!analysis.ok || !analysis.program) return 1;
    if (opt.checkOnly) return 0;
    std::unique_ptr<algo::Program> prog = std::move(analysis.program);

    // 3. Target machine for the host (needed for DataLayout before CodeGen)
    InitializeNativeTarget();
    InitializeNativeTargetAsmPrinter();
    InitializeNativeTargetAsmParser();
    std::string tripleStr = sys::getDefaultTargetTriple();
    Triple targetTriple(tripleStr);
    std::string err;
#if LLVM_VERSION_MAJOR >= 21
    const Target* target = TargetRegistry::lookupTarget(targetTriple, err);
#else
    const Target* target = TargetRegistry::lookupTarget(tripleStr, err);
#endif
    if (!target) {
        errs() << "algoc : " << err << "\n";
        return 1;
    }
#if LLVM_VERSION_MAJOR >= 21
    std::unique_ptr<TargetMachine> tm(
        target->createTargetMachine(targetTriple, "generic", "", TargetOptions(), Reloc::PIC_));
#else
    std::unique_ptr<TargetMachine> tm(
        target->createTargetMachine(tripleStr, "generic", "", TargetOptions(), Reloc::PIC_));
#endif
    DataLayout dl = tm->createDataLayout();

    // 4. Middle: generate LLVM IR
    auto ctx = std::make_unique<LLVMContext>();
    std::unique_ptr<Module> mod = algo::CodeGen(*ctx, opt.input, dl).generate(*prog);
    if (!mod) return 1;
#if LLVM_VERSION_MAJOR >= 21
    mod->setTargetTriple(targetTriple);
#else
    mod->setTargetTriple(tripleStr);
#endif

    optimize(*mod, tm.get(), opt.optLevel);

    if (opt.runJIT) {
        return runWithJIT(std::move(mod), std::move(ctx));
    }

    if (opt.emitLLVM) {
        if (opt.output == "-") {
            mod->print(outs(), nullptr);
            return 0;
        }
        std::error_code ec;
        raw_fd_ostream out(opt.output, ec, sys::fs::OF_None);
        if (ec) {
            errs() << "algoc : impossible d'écrire " << opt.output << " : " << ec.message() << "\n";
            return 1;
        }
        mod->print(out, nullptr);
        return 0;
    }

    std::string obj = opt.compileOnly ? opt.output : opt.output + ".o";
    if (!emitObject(*mod, tm.get(), obj)) return 1;
    if (opt.compileOnly) return 0;

    bool ok = link(argv[0], obj, opt.output);
    sys::fs::remove(obj);
    return ok ? 0 : 1;
}
