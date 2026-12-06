#include "Lexer.h"

#include <cctype>
#include <cstdlib>
#include <unordered_map>

namespace algo {

// Latin-1 letters U+00C0..U+00FF folded to lowercase ASCII ('*' = not a letter).
static const char kFold[] = "aaaaaaaceeeeiiiidnooooo*ouuuuyts"  // U+00C0..U+00DF
                            "aaaaaaaceeeeiiiidnooooo*ouuuuyty"; // U+00E0..U+00FF

static const std::unordered_map<std::string, Tok> kKeywords = {
    {"algorithme", Tok::KwAlgorithme}, {"const", Tok::KwConst},
    {"var", Tok::KwVar},               {"debut", Tok::KwDebut},
    {"fin", Tok::KwFin},               {"entier", Tok::KwEntier},
    {"reel", Tok::KwReel},             {"booleen", Tok::KwBooleen},
    {"caractere", Tok::KwCaractere},   {"chaine", Tok::KwChaine},
    {"tableau", Tok::KwTableau},       {"de", Tok::KwDe},
    {"si", Tok::KwSi},                 {"alors", Tok::KwAlors},
    {"sinon", Tok::KwSinon},           {"sinonsi", Tok::KwSinonSi},
    {"finsi", Tok::KwFinSi},           {"tantque", Tok::KwTantQue},
    {"faire", Tok::KwFaire},           {"fintantque", Tok::KwFinTantQue},
    {"pour", Tok::KwPour},             {"pas", Tok::KwPas},
    {"finpour", Tok::KwFinPour},       {"repeter", Tok::KwRepeter},
    {"jusqua", Tok::KwJusqua},         {"fonction", Tok::KwFonction},
    {"finfonction", Tok::KwFinFonction}, {"procedure", Tok::KwProcedure},
    {"finprocedure", Tok::KwFinProcedure}, {"retourner", Tok::KwRetourner},
    {"lire", Tok::KwLire},             {"ecrire", Tok::KwEcrire},
    {"et", Tok::KwEt},                 {"ou", Tok::KwOu},
    {"non", Tok::KwNon},               {"div", Tok::KwDiv},
    {"mod", Tok::KwMod},               {"vrai", Tok::KwVrai},
    {"faux", Tok::KwFaux},
};

namespace {

class Lexer {
public:
    explicit Lexer(const std::string& s) : src(s) {}
    std::vector<Token> run();

private:
    const std::string& src;
    size_t i = 0;
    int line = 1, col = 1;

    unsigned char cur(size_t k = 0) const { return i + k < src.size() ? static_cast<unsigned char>(src[i + k]) : 0; }
    void advance(size_t n = 1) {
        for (size_t k = 0; k < n && i < src.size(); ++k, ++i) {
            if (src[i] == '\n') { ++line; col = 1; }
            else if ((static_cast<unsigned char>(src[i]) & 0xC0) != 0x80) ++col; // count code points, not bytes
        }
    }
    bool startsWith(const char* s) const { return src.compare(i, std::char_traits<char>::length(s), s) == 0; }
    bool isWordStart() const {
        return (cur() < 0x80 && std::isalpha(cur())) || cur() == '_' ||
               (cur() == 0xC3 && (cur(1) & 0xC0) == 0x80);
    }

    void skipSpaceAndComments();
    Token word();
    Token number();
    Token string();
    Token character();
};

void Lexer::skipSpaceAndComments() {
    for (;;) {
        if (cur() && cur() < 0x80 && std::isspace(cur())) advance();
        else if (startsWith("//")) { while (cur() && cur() != '\n') advance(); }
        else if (startsWith("/*")) {
            Loc start{line, col};
            advance(2);
            while (cur() && !startsWith("*/")) advance();
            if (!cur()) fatal(start, "commentaire /* non terminé");
            advance(2);
        } else return;
    }
}

Token Lexer::word() {
    Token t{Tok::Ident, "", {line, col}};
    std::string raw;
    for (;;) {
        unsigned char c = cur();
        if ((c < 0x80 && std::isalnum(c)) || c == '_') {
            raw += static_cast<char>(c);
            t.text += static_cast<char>(std::tolower(c));
            advance();
        } else if (c == 0xC3 && (cur(1) & 0xC0) == 0x80) { // é, à, ç, ...
            char f = kFold[cur(1) & 0x3F];
            if (f == '*') fatal({line, col}, "caractère inattendu dans un identificateur");
            raw += src.substr(i, 2);
            t.text += f;
            advance(2);
        } else if (t.text == "jusqu" && (c == '\'' || startsWith("\xE2\x80\x99"))) {
            advance(c == '\'' ? 1 : 3); // jusqu'à / jusqu’à
        } else {
            break;
        }
    }
    if (raw == "\xC3\xA0" || raw == "\xC3\x80") { t.kind = Tok::KwA; t.endLoc = {line, col}; return t; } // "à"
    auto kw = kKeywords.find(t.text);
    if (kw != kKeywords.end()) t.kind = kw->second;
    t.endLoc = {line, col};
    return t;
}

Token Lexer::number() {
    Token t{Tok::IntLit, "", {line, col}};
    while (std::isdigit(cur())) { t.text += static_cast<char>(cur()); advance(); }
    // "1.5" is a real; "1..10" is an integer followed by "..".
    if (cur() == '.' && std::isdigit(cur(1))) {
        t.kind = Tok::RealLit;
        t.text += '.';
        advance();
        while (std::isdigit(cur())) { t.text += static_cast<char>(cur()); advance(); }
    }
    if ((cur() == 'e' || cur() == 'E') &&
        (std::isdigit(cur(1)) || ((cur(1) == '-' || cur(1) == '+') && std::isdigit(cur(2))))) {
        t.kind = Tok::RealLit;
        t.text += 'e';
        advance();
        if (cur() == '-' || cur() == '+') { t.text += static_cast<char>(cur()); advance(); }
        while (std::isdigit(cur())) { t.text += static_cast<char>(cur()); advance(); }
    }
    if (t.kind == Tok::IntLit) t.ival = std::strtoll(t.text.c_str(), nullptr, 10);
    else t.rval = std::strtod(t.text.c_str(), nullptr);
    t.endLoc = {line, col};
    return t;
}

static char escape(unsigned char c) {
    switch (c) {
        case 'n': return '\n';
        case 't': return '\t';
        case '0': return '\0';
        default: return static_cast<char>(c); // \\ \" \'
    }
}

Token Lexer::string() {
    Token t{Tok::StrLit, "", {line, col}};
    advance(); // opening "
    while (cur() != '"') {
        if (!cur() || cur() == '\n') fatal(t.loc, "chaîne non terminée");
        if (cur() == '\\') {
            advance();
            if (!cur() || cur() == '\n') fatal(t.loc, "chaîne non terminée");
            t.text += escape(cur());
            advance();
        } else {
            t.text += static_cast<char>(cur());
            advance();
        }
    }
    advance(); // closing "
    t.endLoc = {line, col};
    return t;
}

Token Lexer::character() {
    Token t{Tok::CharLit, "", {line, col}};
    advance(); // opening '
    if (cur() == '\\') {
        advance();
        if (!cur() || cur() == '\n') fatal(t.loc, "caractère mal formé (attendu : 'x')");
        t.ival = static_cast<unsigned char>(escape(cur()));
        advance();
    } else if (cur() >= 0x80) {
        fatal(t.loc, "un Caractère doit être un caractère ASCII");
    } else if (!cur() || cur() == '\n') {
        fatal(t.loc, "caractère mal formé (attendu : 'x')");
    } else {
        t.ival = cur();
        advance();
    }
    if (cur() != '\'') fatal(t.loc, "caractère mal formé (attendu : 'x')");
    advance();
    t.endLoc = {line, col};
    return t;
}

std::vector<Token> Lexer::run() {
    std::vector<Token> out;
    if (startsWith("\xEF\xBB\xBF")) i += 3; // skip optional UTF-8 BOM
    for (;;) {
        skipSpaceAndComments();
        Loc loc{line, col};
        auto sym = [&](Tok k, size_t len) {
            std::string txt = src.substr(i, len);
            advance(len);
            out.push_back({k, std::move(txt), loc, 0, 0.0, {line, col}});
        };
        unsigned char c = cur();
        if (!c) { out.push_back({Tok::Eof, "", loc, 0, 0.0, loc}); break; }
        if (isWordStart()) out.push_back(word());
        else if (std::isdigit(c)) out.push_back(number());
        else if (c == '"') out.push_back(string());
        else if (c == '\'') out.push_back(character());
        else if (startsWith("\xE2\x86\x90")) sym(Tok::Assign, 3); // ←
        else if (startsWith("\xE2\x89\xA0")) sym(Tok::Ne, 3);     // ≠
        else if (startsWith("\xE2\x89\xA4")) sym(Tok::Le, 3);     // ≤
        else if (startsWith("\xE2\x89\xA5")) sym(Tok::Ge, 3);     // ≥
        else if (startsWith("<-") || startsWith(":=")) sym(Tok::Assign, 2);
        else if (startsWith("<>") || startsWith("!=")) sym(Tok::Ne, 2);
        else if (startsWith("<=")) sym(Tok::Le, 2);
        else if (startsWith(">=")) sym(Tok::Ge, 2);
        else if (startsWith("..")) sym(Tok::DotDot, 2);
        else {
            switch (c) {
                case '+': sym(Tok::Plus, 1); break;
                case '-': sym(Tok::Minus, 1); break;
                case '*': sym(Tok::Star, 1); break;
                case '/': sym(Tok::Slash, 1); break;
                case '=': sym(Tok::Eq, 1); break;
                case '<': sym(Tok::Lt, 1); break;
                case '>': sym(Tok::Gt, 1); break;
                case '(': sym(Tok::LParen, 1); break;
                case ')': sym(Tok::RParen, 1); break;
                case '[': sym(Tok::LBracket, 1); break;
                case ']': sym(Tok::RBracket, 1); break;
                case ',': sym(Tok::Comma, 1); break;
                case ':': sym(Tok::Colon, 1); break;
                case ';': sym(Tok::Semicolon, 1); break;
                default: fatal(loc, std::string("caractère inattendu '") + static_cast<char>(c) + "'");
            }
        }
    }
    return out;
}

// Merge two-word keywords written on one line: "Fin Si", "Tant que", "Sinon Si"...
std::vector<Token> mergeKeywords(std::vector<Token> in) {
    std::vector<Token> out;
    auto sameLine = [](const Token& a, const Token& b) { return a.loc.line == b.loc.line; };
    auto isWord = [](const Token& t, const char* w) { return t.kind == Tok::Ident && t.text == w; };
    for (size_t k = 0; k < in.size(); ++k) {
        Token t = in[k];
        // "tant que" -> TantQue
        if (isWord(t, "tant") && k + 1 < in.size() && isWord(in[k + 1], "que") &&
            sameLine(t, in[k + 1])) {
            t.kind = Tok::KwTantQue;
            t.endLoc = in[k + 1].endLoc;
            ++k;
        }
        if (!out.empty() && sameLine(out.back(), t)) {
            Token& prev = out.back();
            Tok merged = Tok::Eof;
            if (prev.kind == Tok::KwSinon && t.kind == Tok::KwSi) merged = Tok::KwSinonSi;
            if (prev.kind == Tok::KwFin) {
                switch (t.kind) {
                    case Tok::KwSi: merged = Tok::KwFinSi; break;
                    case Tok::KwPour: merged = Tok::KwFinPour; break;
                    case Tok::KwTantQue: merged = Tok::KwFinTantQue; break;
                    case Tok::KwFonction: merged = Tok::KwFinFonction; break;
                    case Tok::KwProcedure: merged = Tok::KwFinProcedure; break;
                    default: break;
                }
            }
            if (merged != Tok::Eof) { prev.kind = merged; prev.endLoc = t.endLoc; continue; }
        }
        out.push_back(t);
    }
    return out;
}

} // namespace

std::vector<Token> lex(const std::string& src) { return mergeKeywords(Lexer(src).run()); }

const char* tokName(Tok t) {
    switch (t) {
        case Tok::Eof: return "fin de fichier";
        case Tok::Ident: return "identificateur";
        case Tok::IntLit: return "entier";
        case Tok::RealLit: return "réel";
        case Tok::StrLit: return "chaîne";
        case Tok::CharLit: return "caractère";
        case Tok::KwAlgorithme: return "Algorithme";
        case Tok::KwDebut: return "Début";
        case Tok::KwFin: return "Fin";
        case Tok::KwAlors: return "Alors";
        case Tok::KwFinSi: return "FinSi";
        case Tok::KwFaire: return "Faire";
        case Tok::KwFinTantQue: return "FinTantQue";
        case Tok::KwFinPour: return "FinPour";
        case Tok::KwJusqua: return "Jusqu'à";
        case Tok::KwFinFonction: return "FinFonction";
        case Tok::KwFinProcedure: return "FinProcédure";
        case Tok::KwDe: return "de";
        case Tok::KwA: return "a";
        case Tok::Assign: return "←";
        case Tok::LParen: return "(";
        case Tok::RParen: return ")";
        case Tok::LBracket: return "[";
        case Tok::RBracket: return "]";
        case Tok::Colon: return ":";
        case Tok::Eq: return "=";
        case Tok::DotDot: return "..";
        default: return "symbole";
    }
}

} // namespace algo
