// algo_cli.cpp - standalone user-facing CLI wrapper (`algo run`, `algo build`, `algo ir`).
// Compiled without LLVM dependencies so it launches cleanly from any terminal on Windows/Linux.
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

static void usage() {
    std::cerr << "usage :\n"
              << "  algo run <fichier.algo> [-O0|-O1|-O2|-O3]\n"
              << "  algo check <fichier.algo>\n"
              << "  algo lsp\n"
              << "  algo build <fichier.algo> [-o sortie] [-O0|-O1|-O2|-O3] [-c] [--emit-llvm]\n"
              << "  algo ir <fichier.algo> [-O0|-O1|-O2|-O3] [-o sortie]\n"
              << "  algo <fichier.algo> [-O0|-O1|-O2|-O3]   (raccourci pour run)\n";
    std::exit(1);
}

static fs::path executableDir(const char* argv0) {
#ifdef _WIN32
    wchar_t buf[MAX_PATH];
    DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (len > 0 && len < MAX_PATH) return fs::path(buf).parent_path();
#else
    std::error_code ec;
    fs::path exe = fs::read_symlink("/proc/self/exe", ec);
    if (!ec) return exe.parent_path();
#endif
    if (argv0) {
        fs::path p(argv0);
        if (p.has_parent_path()) return p.parent_path();
    }
    return fs::current_path();
}

static fs::path findAlgoc(const char* argv0) {
#ifdef _WIN32
    const char* binName = "algoc.exe";
#else
    const char* binName = "algoc";
#endif
    fs::path dir = executableDir(argv0);
    fs::path sibling = dir / binName;
    if (fs::exists(sibling)) return sibling;
    return fs::path(binName);
}

#ifdef _WIN32
static void ensureMsys2InPath() {
    const wchar_t* candidates[] = {
        L"C:\\msys64\\ucrt64\\bin",
        L"C:\\msys64\\mingw64\\bin",
        L"C:\\msys64\\clang64\\bin",
    };
    DWORD need = GetEnvironmentVariableW(L"PATH", nullptr, 0);
    std::wstring curPath;
    if (need > 0) {
        curPath.resize(need);
        GetEnvironmentVariableW(L"PATH", curPath.data(), need);
        if (!curPath.empty() && curPath.back() == L'\0') curPath.pop_back();
    }
    std::wstring prefix;
    for (const wchar_t* dir : candidates) {
        if (fs::exists(dir) && curPath.find(dir) == std::wstring::npos) {
            if (!prefix.empty()) prefix += L";";
            prefix += dir;
        }
    }
    if (!prefix.empty()) {
        std::wstring nextPath = prefix + (curPath.empty() ? L"" : L";" + curPath);
        SetEnvironmentVariableW(L"PATH", nextPath.c_str());
    }
}

static std::wstring toWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(len - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), len);
    return w;
}

static std::wstring quoteWinArg(const std::wstring& arg) {
    if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) return arg;
    std::wstring out = L"\"";
    for (size_t i = 0; i < arg.size(); ++i) {
        size_t backslashes = 0;
        while (i < arg.size() && arg[i] == L'\\') { ++backslashes; ++i; }
        if (i == arg.size()) {
            out.append(backslashes * 2, L'\\');
            break;
        }
        if (arg[i] == L'"') {
            out.append(backslashes * 2 + 1, L'\\');
            out.push_back(L'"');
        } else {
            out.append(backslashes, L'\\');
            out.push_back(arg[i]);
        }
    }
    out.push_back(L'"');
    return out;
}

static int runProcess(const fs::path& exe, const std::vector<std::string>& args) {
    ensureMsys2InPath();
    std::wstring cmd = quoteWinArg(exe.wstring());
    for (const auto& a : args) {
        cmd.push_back(L' ');
        cmd += quoteWinArg(toWide(a));
    }
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli{};
        jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));
    }
    DWORD flags = job ? CREATE_SUSPENDED : 0;
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, flags, nullptr, nullptr, &si, &pi)) {
        if (job) CloseHandle(job);
        std::cerr << "algo : impossible de lancer " << exe.string() << "\n";
        return 1;
    }
    if (job) {
        AssignProcessToJobObject(job, pi.hProcess);
        ResumeThread(pi.hThread);
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    if (job) CloseHandle(job);
    return static_cast<int>(exitCode);
}
#else
static int runProcess(const fs::path& exe, const std::vector<std::string>& args) {
    std::vector<char*> argv;
    std::string exeStr = exe.string();
    argv.push_back(const_cast<char*>(exeStr.c_str()));
    for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    pid_t pid = fork();
    if (pid < 0) {
        std::cerr << "algo : impossible de lancer " << exeStr << "\n";
        return 1;
    }
    if (pid == 0) {
        execvp(exeStr.c_str(), argv.data());
        _exit(127);
    }
    int status = 0;
    if (waitpid(pid, &status, 0) < 0) return 1;
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return 1;
}
#endif

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
    if (argc < 2) usage();

    std::string cmd = argv[1];
    std::vector<std::string> forwarded;

    if (cmd == "-h" || cmd == "--help" || cmd == "help") {
        usage();
    } else if (cmd == "run") {
        if (argc < 3) usage();
        forwarded.push_back("--run");
        for (int i = 2; i < argc; ++i) forwarded.emplace_back(argv[i]);
    } else if (cmd == "check") {
        if (argc < 3) usage();
        forwarded.push_back("--check");
        for (int i = 2; i < argc; ++i) forwarded.emplace_back(argv[i]);
    } else if (cmd == "lsp") {
        if (argc > 2) usage();
        forwarded.push_back("--lsp");
    } else if (cmd == "build") {
        if (argc < 3) usage();
        for (int i = 2; i < argc; ++i) forwarded.emplace_back(argv[i]);
    } else if (cmd == "ir") {
        if (argc < 3) usage();
        bool hasOut = false;
        forwarded.push_back("--emit-llvm");
        for (int i = 2; i < argc; ++i) {
            std::string a = argv[i];
            if (a == "-o") hasOut = true;
            forwarded.push_back(std::move(a));
        }
        if (!hasOut) {
            forwarded.push_back("-o");
            forwarded.push_back("-");
        }
    } else if (!cmd.empty() && cmd[0] != '-') {
        // `algo file.algo` -> shorthand for `algo run file.algo`
        forwarded.push_back("--run");
        for (int i = 1; i < argc; ++i) forwarded.emplace_back(argv[i]);
    } else {
        usage();
    }

    return runProcess(findAlgoc(argv[0]), forwarded);
}
