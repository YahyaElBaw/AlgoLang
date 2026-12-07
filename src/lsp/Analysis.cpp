#include "lsp/Analysis.h"
#include "Builtins.h"
#include "Frontend.h"
#include "Lexer.h"

#include <algorithm>
#include <cctype>
#include <set>
#include <sstream>
#include <unordered_set>
#include <utility>
#include <vector>

namespace algo::lsp {

using json = nlohmann::json;

namespace {

std::vector<std::string> splitLines(const std::string& source) {
    std::vector<std::string> lines;
    size_t start = 0;
    while (start <= source.size()) {
        size_t nl = source.find('\n', start);
        if (nl == std::string::npos) {
            std::string line = source.substr(start);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            lines.push_back(std::move(line));
            break;
        }
        std::string line = source.substr(start, nl - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(std::move(line));
        start = nl + 1;
    }
    if (lines.empty()) lines.emplace_back();
    return lines;
}

// Decodes one UTF-8 code point starting at byte idx, advancing idx.
uint32_t nextCodePoint(const std::string& s, size_t& idx) {
    unsigned char b0 = static_cast<unsigned char>(s[idx]);
    if (b0 < 0x80) {
        ++idx;
        return b0;
    }
    uint32_t cp = 0;
    size_t extra = 0;
    if ((b0 & 0xE0) == 0xC0) { cp = b0 & 0x1F; extra = 1; }
    else if ((b0 & 0xF0) == 0xE0) { cp = b0 & 0x0F; extra = 2; }
    else if ((b0 & 0xF8) == 0xF0) { cp = b0 & 0x07; extra = 3; }
    else { ++idx; return 0xFFFD; }
    ++idx;
    for (size_t k = 0; k < extra && idx < s.size(); ++k) {
        unsigned char bx = static_cast<unsigned char>(s[idx]);
        if ((bx & 0xC0) != 0x80) break;
        cp = (cp << 6) | (bx & 0x3F);
        ++idx;
    }
    return cp;
}

int utf16Len(uint32_t cp) { return cp >= 0x10000 ? 2 : 1; }

// Returns byte offset in a single line corresponding to 1-based code-point column col1.
size_t byteOffsetAtCodePointCol(const std::string& line, int col1) {
    int target = std::max(0, col1 - 1);
    size_t idx = 0;
    for (int c = 0; c < target && idx < line.size(); ++c) {
        nextCodePoint(line, idx);
    }
    return idx;
}

int utf16AtCodePointCol(const std::string& line, int col1) {
    int target = std::max(0, col1 - 1);
    size_t idx = 0;
    int u16 = 0;
    for (int c = 0; c < target && idx < line.size(); ++c) {
        u16 += utf16Len(nextCodePoint(line, idx));
    }
    return u16;
}

bool isAlgoWordChar(uint32_t cp) {
    if (cp < 0x80) {
        return std::isalnum(static_cast<unsigned char>(cp)) || cp == '_';
    }
    return cp >= 0xC0 && cp <= 0xFF;
}

std::string sliceLineSpan(const std::vector<std::string>& lines, Loc start, Loc end) {
    if (start.line <= 0 || start.line > static_cast<int>(lines.size())) return "";
    if (end.line != start.line || end.col <= start.col) return "";
    const std::string& line = lines[static_cast<size_t>(start.line - 1)];
    size_t b0 = byteOffsetAtCodePointCol(line, start.col);
    size_t b1 = byteOffsetAtCodePointCol(line, end.col);
    if (b1 <= b0 || b0 >= line.size()) return "";
    return line.substr(b0, std::min(b1, line.size()) - b0);
}

json makeRangeJson(const LspRange& r) {
    return json{
        {"start", {{"line", r.start.line}, {"character", r.start.character}}},
        {"end", {{"line", r.end.line}, {"character", r.end.character}}},
    };
}

LspRange lineTokenRange(const std::vector<std::string>& lines, Loc start, Loc end) {
    if (start.line <= 0 || start.line > static_cast<int>(lines.size())) {
        return LspRange{{0, 0}, {0, 1}};
    }
    int lspLine = start.line - 1;
    const std::string& line = lines[static_cast<size_t>(lspLine)];
    int startU16 = utf16AtCodePointCol(line, start.col);
    int endU16 = startU16 + 1;
    if (end.line == start.line && end.col > start.col) {
        endU16 = utf16AtCodePointCol(line, end.col);
    } else if (end.line > start.line) {
        endU16 = utf16AtCodePointCol(line, static_cast<int>(line.size()) + 1);
    } else {
        size_t idx = byteOffsetAtCodePointCol(line, start.col);
        if (idx < line.size()) {
            size_t scan = idx;
            uint32_t firstCp = nextCodePoint(line, scan);
            int width = utf16Len(firstCp);
            if (isAlgoWordChar(firstCp)) {
                while (scan < line.size()) {
                    size_t nextIdx = scan;
                    uint32_t cp = nextCodePoint(line, nextIdx);
                    if (!isAlgoWordChar(cp)) break;
                    width += utf16Len(cp);
                    scan = nextIdx;
                }
            }
            endU16 = startU16 + width;
        }
    }
    return LspRange{{lspLine, startU16}, {lspLine, std::max(endU16, startU16)}};
}

struct OutlineVar {
    std::string displayName;
    std::string normName;
    std::string typeStr;
    Loc loc;
    Loc endLoc;
    bool isParam = false;
    bool byRef = false;
};

struct OutlineConst {
    std::string displayName;
    std::string normName;
    std::string valueStr;
    Loc loc;
    Loc endLoc;
};

struct OutlineSubprogram {
    std::string displayName;
    std::string normName;
    bool isFunction = false;
    std::string returnTypeStr;
    Loc loc;
    Loc endLoc;
    int bodyEndLine = 0; // 1-based inclusive end line
    std::vector<OutlineVar> params;
    std::vector<OutlineVar> locals;
};

struct ParsedOutline {
    std::string algoName = "Algorithme";
    Loc algoLoc{1, 1};
    Loc algoEndLoc{1, 1};
    bool hasAlgo = false;
    int mainStartLine = 0;
    int totalLines = 1;
    std::vector<OutlineConst> consts;
    std::vector<OutlineVar> mainLocals;
    std::vector<OutlineSubprogram> subprograms;
};

std::string foldNorm(const std::string& raw) {
    static const char kFold[] = "aaaaaaaceeeeiiiidnooooo*ouuuuyts"
                                "aaaaaaaceeeeiiiidnooooo*ouuuuyty";
    std::string out;
    for (size_t k = 0; k < raw.size(); ++k) {
        unsigned char c = static_cast<unsigned char>(raw[k]);
        if (c < 0x80) {
            out += static_cast<char>(std::tolower(c));
        } else if (c == 0xC3 && k + 1 < raw.size() &&
                   (static_cast<unsigned char>(raw[k + 1]) & 0xC0) == 0x80) {
            out += kFold[static_cast<unsigned char>(raw[k + 1]) & 0x3F];
            ++k;
        }
    }
    return out;
}

std::string tokTextRaw(const std::vector<std::string>& lines, const Token& t) {
    std::string s = sliceLineSpan(lines, t.loc, t.endLoc);
    return s.empty() ? t.text : s;
}

std::string parseTypeText(const std::vector<Token>& toks,
                          size_t& idx,
                          const std::vector<std::string>& lines) {
    if (idx >= toks.size()) return "";
    const Token& t = toks[idx];
    switch (t.kind) {
        case Tok::KwEntier: ++idx; return "Entier";
        case Tok::KwReel: ++idx; return "Réel";
        case Tok::KwBooleen: ++idx; return "Booléen";
        case Tok::KwCaractere: ++idx; return "Caractère";
        case Tok::KwChaine: ++idx; return "Chaîne";
        case Tok::KwTableau: {
            std::string out = "Tableau[";
            ++idx;
            if (idx < toks.size() && toks[idx].kind == Tok::LBracket) {
                ++idx;
                int depth = 1;
                while (idx < toks.size() && depth > 0) {
                    if (toks[idx].kind == Tok::LBracket) ++depth;
                    else if (toks[idx].kind == Tok::RBracket) {
                        --depth;
                        if (depth == 0) { ++idx; break; }
                    }
                    out += tokTextRaw(lines, toks[idx]);
                    ++idx;
                }
            }
            out += "]";
            if (idx < toks.size() && toks[idx].kind == Tok::KwDe) {
                ++idx;
                out += " de " + parseTypeText(toks, idx, lines);
            }
            return out;
        }
        default: return "";
    }
}

void parseVarSection(const std::vector<Token>& toks,
                     size_t& idx,
                     const std::vector<std::string>& lines,
                     std::vector<OutlineVar>& out) {
    ++idx; // Var
    while (idx < toks.size() && toks[idx].kind == Tok::Ident) {
        std::vector<std::pair<std::string, const Token*>> group;
        while (idx < toks.size() && toks[idx].kind == Tok::Ident) {
            group.emplace_back(tokTextRaw(lines, toks[idx]), &toks[idx]);
            ++idx;
            if (idx < toks.size() && toks[idx].kind == Tok::Comma) { ++idx; continue; }
            break;
        }
        std::string typeStr;
        if (idx < toks.size() && toks[idx].kind == Tok::Colon) {
            ++idx;
            typeStr = parseTypeText(toks, idx, lines);
        }
        for (const auto& item : group) {
            out.push_back(OutlineVar{
                item.first,
                item.second->text,
                typeStr,
                item.second->loc,
                item.second->endLoc,
                false,
                false,
            });
        }
        if (idx < toks.size() && toks[idx].kind == Tok::Semicolon) ++idx;
    }
}

// Builds a tolerant declaration outline directly from tokens so completion & outline
// remain useful even while the user is typing incomplete statements.
ParsedOutline scanOutlineFromTokens(const std::string& source) {
    ParsedOutline outline;
    std::vector<std::string> lines = splitLines(source);
    outline.totalLines = static_cast<int>(lines.size());

    std::vector<Token> toks;
    {
        DiagSession quiet(false);
        try {
            toks = lex(source);
        } catch (const CompileError&) {
            // Lexer failed mid-line (e.g. unclosed string at end of partial input):
            // re-lex only complete preceding lines so declarations stay visible.
            size_t lastNl = source.rfind('\n');
            if (lastNl != std::string::npos) {
                try {
                    toks = lex(source.substr(0, lastNl + 1));
                } catch (const CompileError&) {
                    return outline;
                }
            } else {
                return outline;
            }
        }
    }

    size_t i = 0;
    while (i < toks.size() && toks[i].kind != Tok::Eof) {
        const Token& t = toks[i];
        if (t.kind == Tok::KwAlgorithme) {
            outline.hasAlgo = true;
            outline.algoLoc = t.loc;
            outline.algoEndLoc = t.endLoc;
            ++i;
            if (i < toks.size() && toks[i].kind == Tok::Ident) {
                outline.algoName = tokTextRaw(lines, toks[i]);
                outline.algoEndLoc = toks[i].endLoc;
                ++i;
            }
            continue;
        }
        if (t.kind == Tok::KwConst) {
            ++i;
            while (i < toks.size() && toks[i].kind == Tok::Ident) {
                const Token& nameTok = toks[i];
                std::string disp = tokTextRaw(lines, nameTok);
                ++i;
                std::string valStr;
                if (i < toks.size() && toks[i].kind == Tok::Eq) {
                    ++i;
                    if (i < toks.size() && toks[i].kind == Tok::Minus) {
                        valStr += "-";
                        ++i;
                    }
                    if (i < toks.size() && toks[i].kind != Tok::Eof) {
                        valStr += tokTextRaw(lines, toks[i]);
                        ++i;
                    }
                }
                outline.consts.push_back(OutlineConst{
                    disp, nameTok.text, valStr, nameTok.loc, nameTok.endLoc
                });
                if (i < toks.size() && toks[i].kind == Tok::Semicolon) ++i;
            }
            continue;
        }
        if (t.kind == Tok::KwVar) {
            parseVarSection(toks, i, lines, outline.mainLocals);
            continue;
        }
        if (t.kind == Tok::KwFonction || t.kind == Tok::KwProcedure) {
            OutlineSubprogram sub;
            sub.isFunction = (t.kind == Tok::KwFonction);
            sub.loc = t.loc;
            sub.endLoc = t.endLoc;
            ++i;
            if (i < toks.size() && toks[i].kind == Tok::Ident) {
                sub.displayName = tokTextRaw(lines, toks[i]);
                sub.normName = toks[i].text;
                sub.endLoc = toks[i].endLoc;
                ++i;
            }
            if (i < toks.size() && toks[i].kind == Tok::LParen) {
                ++i;
                while (i < toks.size() && toks[i].kind != Tok::RParen && toks[i].kind != Tok::Eof) {
                    bool byRef = false;
                    if (toks[i].kind == Tok::KwVar) { byRef = true; ++i; }
                    std::vector<std::pair<std::string, const Token*>> group;
                    while (i < toks.size() && toks[i].kind == Tok::Ident) {
                        group.emplace_back(tokTextRaw(lines, toks[i]), &toks[i]);
                        ++i;
                        if (i < toks.size() && toks[i].kind == Tok::Comma) { ++i; continue; }
                        break;
                    }
                    std::string typeStr;
                    if (i < toks.size() && toks[i].kind == Tok::Colon) {
                        ++i;
                        typeStr = parseTypeText(toks, i, lines);
                    }
                    for (const auto& item : group) {
                        sub.params.push_back(OutlineVar{
                            item.first, item.second->text, typeStr,
                            item.second->loc, item.second->endLoc, true, byRef
                        });
                    }
                    if (i < toks.size() && (toks[i].kind == Tok::Semicolon || toks[i].kind == Tok::Comma))
                        ++i;
                    else if (i < toks.size() && toks[i].kind != Tok::RParen)
                        break;
                }
                if (i < toks.size() && toks[i].kind == Tok::RParen) ++i;
            }
            if (sub.isFunction && i < toks.size() && toks[i].kind == Tok::Colon) {
                ++i;
                sub.returnTypeStr = parseTypeText(toks, i, lines);
            }
            while (i < toks.size() && toks[i].kind == Tok::KwVar) {
                parseVarSection(toks, i, lines, sub.locals);
            }
            // Scan until matching end of subprogram (FinFonction/FinProcedure or outer Fin)
            int nesting = 0;
            while (i < toks.size() && toks[i].kind != Tok::Eof) {
                Tok k = toks[i].kind;
                if (k == Tok::KwSi || k == Tok::KwPour || k == Tok::KwTantQue || k == Tok::KwRepeter) {
                    ++nesting;
                } else if (k == Tok::KwFinSi || k == Tok::KwFinPour ||
                           k == Tok::KwFinTantQue || k == Tok::KwJusqua) {
                    if (nesting > 0) --nesting;
                } else if (k == Tok::KwFinFonction || k == Tok::KwFinProcedure ||
                           (k == Tok::KwFin && nesting == 0)) {
                    sub.bodyEndLine = toks[i].loc.line;
                    ++i;
                    break;
                } else if (k == Tok::KwFonction || k == Tok::KwProcedure || k == Tok::KwDebut) {
                    // Missing closing FinFonction before next top-level block
                    if (nesting == 0 && i > 0 && toks[i - 1].kind != Tok::KwVar &&
                        toks[i - 1].kind != Tok::RParen && toks[i - 1].kind != Tok::Colon) {
                        if (k != Tok::KwDebut) {
                            sub.bodyEndLine = toks[i].loc.line - 1;
                            break;
                        }
                    }
                }
                sub.bodyEndLine = toks[i].loc.line;
                ++i;
            }
            if (sub.bodyEndLine == 0) sub.bodyEndLine = outline.totalLines;
            outline.subprograms.push_back(std::move(sub));
            continue;
        }
        if (t.kind == Tok::KwDebut && outline.mainStartLine == 0) {
            outline.mainStartLine = t.loc.line;
        }
        ++i;
    }

    return outline;
}

std::string formatParams(const std::vector<OutlineVar>& params) {
    std::string out = "(";
    for (size_t k = 0; k < params.size(); ++k) {
        if (k > 0) out += "; ";
        if (params[k].byRef) out += "Var ";
        out += params[k].displayName;
        if (!params[k].typeStr.empty()) out += " : " + params[k].typeStr;
    }
    out += ")";
    return out;
}

json makeCompletionItem(const std::string& label,
                        int kind,
                        const std::string& detail = "",
                        const std::string& insertText = "",
                        bool isSnippet = false) {
    json item = {
        {"label", label},
        {"kind", kind},
    };
    if (!detail.empty()) item["detail"] = detail;
    if (!insertText.empty()) item["insertText"] = insertText;
    if (isSnippet) item["insertTextFormat"] = 2; // Snippet
    return item;
}

} // namespace

LspPosition toLspPosition(const std::string& source, Loc loc) {
    if (loc.line <= 0) return {0, 0};
    std::vector<std::string> lines = splitLines(source);
    int lspLine = std::min(loc.line - 1, static_cast<int>(lines.size()) - 1);
    const std::string& line = lines[static_cast<size_t>(lspLine)];
    return LspPosition{lspLine, utf16AtCodePointCol(line, loc.col)};
}

LspRange toLspRange(const std::string& source, const Diagnostic& diag) {
    std::vector<std::string> lines = splitLines(source);
    return lineTokenRange(lines, diag.loc, diag.endLoc);
}

json diagnoseDocument(const std::string& uri, const std::string& source) {
    AnalysisResult res = analyzeSource(uri, source, /*printErrors=*/false);
    std::vector<std::string> lines = splitLines(source);
    json out = json::array();
    for (const Diagnostic& d : res.diagnostics) {
        LspRange r = lineTokenRange(lines, d.loc, d.endLoc);
        out.push_back({
            {"range", makeRangeJson(r)},
            {"severity", 1},
            {"source", "algo"},
            {"message", d.message},
        });
    }
    return out;
}

json completeAt(const std::string& /*uri*/,
                const std::string& source,
                int lspLine,
                int /*lspCharacter*/) {
    int cursorLine1 = lspLine + 1;
    ParsedOutline outline = scanOutlineFromTokens(source);

    json items = json::array();
    std::unordered_set<std::string> seenNorm;
    auto pushUnique = [&](const std::string& normKey, json item) {
        if (!normKey.empty() && !seenNorm.insert(normKey).second) return;
        items.push_back(std::move(item));
    };

    // 1. Determine enclosing scope (Subprogram vs Main algorithm)
    const OutlineSubprogram* activeSub = nullptr;
    for (const auto& sub : outline.subprograms) {
        if (cursorLine1 >= sub.loc.line && cursorLine1 <= sub.bodyEndLine) {
            activeSub = &sub;
            break;
        }
    }

    // 2. Active in-scope variables (params + locals of current scope)
    if (activeSub) {
        for (const auto& p : activeSub->params) {
            std::string det = p.byRef ? "Paramètre Var : " : "Paramètre : ";
            det += p.typeStr.empty() ? "?" : p.typeStr;
            pushUnique(p.normName, makeCompletionItem(p.displayName, 6, det)); // Variable
        }
        for (const auto& v : activeSub->locals) {
            std::string det = "Variable locale : " + (v.typeStr.empty() ? "?" : v.typeStr);
            pushUnique(v.normName, makeCompletionItem(v.displayName, 6, det));
        }
    } else {
        for (const auto& v : outline.mainLocals) {
            std::string det = "Variable : " + (v.typeStr.empty() ? "?" : v.typeStr);
            pushUnique(v.normName, makeCompletionItem(v.displayName, 6, det));
        }
    }

    // 3. Global constants and subprograms (visible in every scope)
    for (const auto& c : outline.consts) {
        std::string det = "Constante";
        if (!c.valueStr.empty()) det += " = " + c.valueStr;
        pushUnique(c.normName, makeCompletionItem(c.displayName, 21, det)); // Constant
    }
    for (const auto& sub : outline.subprograms) {
        std::string sig = (sub.isFunction ? "Fonction " : "Procédure ") +
                          sub.displayName + formatParams(sub.params);
        if (sub.isFunction && !sub.returnTypeStr.empty()) sig += " : " + sub.returnTypeStr;
        pushUnique(sub.normName, makeCompletionItem(sub.displayName, 3, sig)); // Function
    }

    // 4. Built-in curriculum functions
    {
        unsigned n = 0;
        const BuiltinDocInfo* bList = allBuiltinDocs(n);
        for (unsigned i = 0; i < n; ++i) {
            pushUnique(bList[i].normName,
                       makeCompletionItem(bList[i].displayName, 3, bList[i].detail, bList[i].snippet, true));
        }
    }

    // 5. Types
    static const char* kTypes[] = {"Entier", "Réel", "Booléen", "Caractère", "Chaîne", "Tableau"};
    for (const char* ty : kTypes) {
        pushUnique("type:" + foldNorm(ty), makeCompletionItem(ty, 7, "Type AlgoLang")); // Class/Type
    }

    // 6. Keywords
    static const char* kKeywords[] = {
        "Algorithme", "Const", "Var", "Début", "Fin", "de",
        "Si", "Alors", "SinonSi", "Sinon", "FinSi",
        "TantQue", "Faire", "FinTantQue",
        "Pour", "à", "Pas", "FinPour",
        "Répéter", "Jusqu'à",
        "Fonction", "FinFonction", "Procédure", "FinProcédure", "Retourner",
        "Lire", "Ecrire",
        "et", "ou", "non", "div", "mod", "Vrai", "Faux"
    };
    for (const char* kw : kKeywords) {
        pushUnique("kw:" + foldNorm(kw), makeCompletionItem(kw, 14, "Mot-clé")); // Keyword
    }

    // 7. Snippets (brain.txt section 7.3)
    struct SnippetDef {
        const char* label;
        const char* detail;
        const char* body;
    };
    static const SnippetDef kSnippets[] = {
        {"si", "Bloc Si ... Alors ... FinSi", "Si ${1:condition} Alors\n\t$0\nFinSi"},
        {"sinonsi", "Branche SinonSi ... Alors", "SinonSi ${1:condition} Alors\n\t$0"},
        {"pour", "Boucle Pour ... de ... à ... Faire", "Pour ${1:i} de ${2:1} à ${3:n} Faire\n\t$0\nFinPour"},
        {"tantque", "Boucle TantQue ... Faire", "TantQue ${1:condition} Faire\n\t$0\nFinTantQue"},
        {"repeter", "Boucle Répéter ... Jusqu'à", "Répéter\n\t$0\nJusqu'à ${1:condition}"},
        {"fonction", "Déclaration de Fonction", "Fonction ${1:nom}(${2:x : Entier}) : ${3:Entier}\nDébut\n\t$0\n\tRetourner ${4:0}\nFinFonction"},
        {"procedure", "Déclaration de Procédure", "Procédure ${1:nom}(${2:Var x : Entier})\nDébut\n\t$0\nFinProcédure"},
        {"algorithme", "Squelette d'Algorithme", "Algorithme ${1:Nom}\nVar\n\t${2:i} : ${3:Entier}\nDébut\n\t$0\nFin"},
    };
    for (const auto& sn : kSnippets) {
        items.push_back(makeCompletionItem(sn.label, 15, sn.detail, sn.body, true)); // Snippet
    }

    return items;
}

json documentSymbols(const std::string& /*uri*/, const std::string& source) {
    ParsedOutline outline = scanOutlineFromTokens(source);
    std::vector<std::string> lines = splitLines(source);
    json children = json::array();

    auto toRange = [&](Loc start, int endLine1, Loc endTokLoc) -> json {
        if (endLine1 > start.line) {
            int lspEndLine = std::min(endLine1 - 1, static_cast<int>(lines.size()) - 1);
            int endCh = utf16AtCodePointCol(lines[static_cast<size_t>(lspEndLine)],
                                            static_cast<int>(lines[static_cast<size_t>(lspEndLine)].size()) + 1);
            LspPosition st = toLspPosition(source, start);
            return makeRangeJson(LspRange{st, LspPosition{lspEndLine, endCh}});
        }
        return makeRangeJson(lineTokenRange(lines, start, endTokLoc));
    };

    for (const auto& c : outline.consts) {
        json rng = toRange(c.loc, c.loc.line, c.endLoc);
        children.push_back({
            {"name", c.displayName},
            {"detail", c.valueStr},
            {"kind", 14}, // Constant
            {"range", rng},
            {"selectionRange", rng},
        });
    }

    for (const auto& sub : outline.subprograms) {
        json subChildren = json::array();
        for (const auto& p : sub.params) {
            json pr = toRange(p.loc, p.loc.line, p.endLoc);
            subChildren.push_back({
                {"name", p.displayName},
                {"detail", (p.byRef ? "Var " : "") + p.typeStr},
                {"kind", 13}, // Variable
                {"range", pr},
                {"selectionRange", pr},
            });
        }
        for (const auto& v : sub.locals) {
            json vr = toRange(v.loc, v.loc.line, v.endLoc);
            subChildren.push_back({
                {"name", v.displayName},
                {"detail", v.typeStr},
                {"kind", 13}, // Variable
                {"range", vr},
                {"selectionRange", vr},
            });
        }

        std::string detail = formatParams(sub.params);
        if (sub.isFunction && !sub.returnTypeStr.empty()) detail += " : " + sub.returnTypeStr;

        json selRange = makeRangeJson(lineTokenRange(lines, sub.loc, sub.endLoc));
        json fullRange = toRange(sub.loc, sub.bodyEndLine, sub.endLoc);
        json node = {
            {"name", sub.displayName},
            {"detail", detail},
            {"kind", 12}, // Function
            {"range", fullRange},
            {"selectionRange", selRange},
        };
        if (!subChildren.empty()) node["children"] = std::move(subChildren);
        children.push_back(std::move(node));
    }

    for (const auto& v : outline.mainLocals) {
        json vr = toRange(v.loc, v.loc.line, v.endLoc);
        children.push_back({
            {"name", v.displayName},
            {"detail", v.typeStr},
            {"kind", 13}, // Variable
            {"range", vr},
            {"selectionRange", vr},
        });
    }

    if (!outline.hasAlgo) return children;

    json rootSel = makeRangeJson(lineTokenRange(lines, outline.algoLoc, outline.algoEndLoc));
    json rootFull = toRange(outline.algoLoc, outline.totalLines, outline.algoEndLoc);
    return json::array({
        {
            {"name", outline.algoName},
            {"detail", "Algorithme"},
            {"kind", 2}, // Module
            {"range", rootFull},
            {"selectionRange", rootSel},
            {"children", std::move(children)},
        }
    });
}

namespace {

int utf16OffsetToCodePointCol(const std::string& line, int utf16Target) {
    int col1 = 1;
    int u16 = 0;
    size_t idx = 0;
    while (idx < line.size() && u16 < utf16Target) {
        uint32_t cp = nextCodePoint(line, idx);
        u16 += utf16Len(cp);
        ++col1;
    }
    return col1;
}

struct WordSpan {
    std::string raw;
    std::string norm;
    Loc loc;
    Loc endLoc;
};

WordSpan extractWordAt(const std::vector<std::string>& lines, int lspLine, int lspCharacter) {
    if (lspLine < 0 || lspLine >= static_cast<int>(lines.size())) return {};
    const std::string& line = lines[static_cast<size_t>(lspLine)];
    size_t cursorByte = 0;
    int u16 = 0;
    while (cursorByte < line.size() && u16 < lspCharacter) {
        size_t next = cursorByte;
        uint32_t cp = nextCodePoint(line, next);
        u16 += utf16Len(cp);
        cursorByte = next;
    }

    // Collect code point byte offsets along the line
    std::vector<size_t> cpStarts;
    std::vector<uint32_t> cps;
    size_t pos = 0;
    while (pos < line.size()) {
        cpStarts.push_back(pos);
        cps.push_back(nextCodePoint(line, pos));
    }
    cpStarts.push_back(line.size());

    int cpIdx = static_cast<int>(cps.size());
    for (size_t k = 0; k < cps.size(); ++k) {
        if (cpStarts[k] >= cursorByte) {
            cpIdx = static_cast<int>(k);
            break;
        }
    }

    int targetIdx = -1;
    if (cpIdx < static_cast<int>(cps.size()) && isAlgoWordChar(cps[static_cast<size_t>(cpIdx)])) {
        targetIdx = cpIdx;
    } else if (cpIdx > 0 && isAlgoWordChar(cps[static_cast<size_t>(cpIdx - 1)])) {
        targetIdx = cpIdx - 1;
    }
    if (targetIdx < 0) return {};

    int startIdx = targetIdx;
    while (startIdx > 0 && isAlgoWordChar(cps[static_cast<size_t>(startIdx - 1)])) --startIdx;
    int endIdx = targetIdx + 1;
    while (endIdx < static_cast<int>(cps.size()) && isAlgoWordChar(cps[static_cast<size_t>(endIdx)])) ++endIdx;

    std::string raw = line.substr(
        cpStarts[static_cast<size_t>(startIdx)],
        cpStarts[static_cast<size_t>(endIdx)] - cpStarts[static_cast<size_t>(startIdx)]);
    std::string norm = foldNorm(raw);
    if (norm.rfind("jusqu", 0) == 0 && norm.size() <= 7) norm = "jusqua";
    return WordSpan{
        std::move(raw),
        std::move(norm),
        Loc{lspLine + 1, startIdx + 1},
        Loc{lspLine + 1, endIdx + 1},
    };
}

const OutlineSubprogram* findActiveSubprogram(const ParsedOutline& outline, int cursorLine1) {
    for (const auto& sub : outline.subprograms) {
        if (cursorLine1 >= sub.loc.line && cursorLine1 <= sub.bodyEndLine) {
            return &sub;
        }
    }
    return nullptr;
}

const char* keywordDocFr(const std::string& norm) {
    struct Entry { const char* key; const char* doc; };
    static const Entry kDocs[] = {
        {"algorithme", "**`Algorithme Nom`** — En-tête obligatoire du programme AlgoLang."},
        {"const", "**`Const`** — Déclare des constantes globales littérales (ex. `Const NB = 10`)."},
        {"var", "**`Var`** — Déclare des variables (initialisées à `0` / `0.0` / `Faux` / `\"\"`) ou un paramètre par référence."},
        {"debut", "**`Début`** — Démarre le bloc d'instructions d'un programme ou sous-programme."},
        {"fin", "**`Fin`** — Ferme le bloc principal de l'algorithme ou un sous-programme."},
        {"entier", "**`Entier`** — Entier signé 64 bits (valeur par défaut `0`)."},
        {"reel", "**`Réel`** — Nombre flottant IEEE 754 double précision (valeur par défaut `0.0`)."},
        {"booleen", "**`Booléen`** — Valeur logique `Vrai` ou `Faux` (défaut `Faux`)."},
        {"caractere", "**`Caractère`** — Un caractère ASCII (défaut `'\\0'`)."},
        {"chaine", "**`Chaîne`** — Chaîne de caractères UTF-8 (défaut `\"\"`)."},
        {"tableau", "**`Tableau[lo..hi] de T`** — Tableau fixe indicé de `lo` à `hi` (bornes entières constantes)."},
        {"si", "**`Si condition Alors ... [SinonSi ... Alors] [Sinon ...] FinSi`** — Instruction conditionnelle."},
        {"pour", "**`Pour i de debut à fin [Pas p] Faire ... FinPour`** — Boucle bornée à compteur `Entier` (`Faire` requis)."},
        {"tantque", "**`TantQue condition Faire ... FinTantQue`** — Boucle conditionnelle (`Faire` requis)."},
        {"repeter", "**`Répéter ... Jusqu'à condition`** — Boucle exécutée au moins une fois, arrêtée quand `condition` est `Vrai`."},
        {"fonction", "**`Fonction nom(params) : Type`** — Sous-programme retournant une valeur via `Retourner`."},
        {"procedure", "**`Procédure nom(params)`** — Sous-programme sans valeur de retour."},
        {"retourner", "**`Retourner [expr]`** — Quitte la fonction (avec valeur) ou procédure (sans valeur)."},
        {"lire", "**`Lire(v1, v2, ...)`** — Lit une ou plusieurs variables depuis l'entrée standard."},
        {"ecrire", "**`Ecrire(e1, e2, ...)`** — Affiche les expressions sans séparateur puis un retour à la ligne."},
        {"div", "**`a div b`** — Division entière tronquée (`Entier`)."},
        {"mod", "**`a mod b`** — Reste de la division entière (`Entier`)."},
        {"et", "**`a et b`** — Et logique court-circuit (`Booléen`)."},
        {"ou", "**`a ou b`** — Ou logique court-circuit (`Booléen`)."},
        {"non", "**`non a`** — Négation logique (`Booléen`)."},
    };
    for (const auto& e : kDocs) {
        if (norm == e.key) return e.doc;
    }
    if (const BuiltinDocInfo* bi = findBuiltinDoc(norm.c_str())) {
        return bi->hoverMd;
    }
    return nullptr;
}

} // namespace

json hoverAt(const std::string& /*uri*/,
             const std::string& source,
             int lspLine,
             int lspCharacter) {
    std::vector<std::string> lines = splitLines(source);
    WordSpan w = extractWordAt(lines, lspLine, lspCharacter);
    if (w.norm.empty()) return nullptr;

    ParsedOutline outline = scanOutlineFromTokens(source);
    const OutlineSubprogram* activeSub = findActiveSubprogram(outline, lspLine + 1);
    json rangeJson = makeRangeJson(lineTokenRange(lines, w.loc, w.endLoc));

    auto makeHover = [&](const std::string& md) -> json {
        return json{
            {"contents", {{"kind", "markdown"}, {"value", md}}},
            {"range", rangeJson},
        };
    };

    if (activeSub) {
        for (const auto& p : activeSub->params) {
            if (p.normName == w.norm) {
                std::string sig = std::string(p.byRef ? "Paramètre Var " : "Paramètre ") +
                                  p.displayName + " : " + (p.typeStr.empty() ? "?" : p.typeStr);
                return makeHover("```algo\n" + sig + "\n```");
            }
        }
        for (const auto& v : activeSub->locals) {
            if (v.normName == w.norm) {
                return makeHover("```algo\nVar " + v.displayName + " : " +
                                 (v.typeStr.empty() ? "?" : v.typeStr) + "\n```");
            }
        }
    } else {
        for (const auto& v : outline.mainLocals) {
            if (v.normName == w.norm) {
                return makeHover("```algo\nVar " + v.displayName + " : " +
                                 (v.typeStr.empty() ? "?" : v.typeStr) + "\n```");
            }
        }
    }

    for (const auto& c : outline.consts) {
        if (c.normName == w.norm) {
            return makeHover("```algo\nConst " + c.displayName +
                             (c.valueStr.empty() ? "" : " = " + c.valueStr) + "\n```");
        }
    }

    for (const auto& sub : outline.subprograms) {
        if (sub.normName == w.norm) {
            std::string sig = (sub.isFunction ? "Fonction " : "Procédure ") +
                              sub.displayName + formatParams(sub.params);
            if (sub.isFunction && !sub.returnTypeStr.empty()) sig += " : " + sub.returnTypeStr;
            return makeHover("```algo\n" + sig + "\n```");
        }
    }

    if (const char* doc = keywordDocFr(w.norm)) {
        return makeHover(doc);
    }

    return nullptr;
}

json definitionAt(const std::string& uri,
                  const std::string& source,
                  int lspLine,
                  int lspCharacter) {
    std::vector<std::string> lines = splitLines(source);
    WordSpan w = extractWordAt(lines, lspLine, lspCharacter);
    if (w.norm.empty()) return nullptr;

    ParsedOutline outline = scanOutlineFromTokens(source);
    const OutlineSubprogram* activeSub = findActiveSubprogram(outline, lspLine + 1);

    auto makeLoc = [&](Loc start, Loc end) -> json {
        return json{
            {"uri", uri},
            {"range", makeRangeJson(lineTokenRange(lines, start, end))},
        };
    };

    if (activeSub) {
        for (const auto& p : activeSub->params) {
            if (p.normName == w.norm) return makeLoc(p.loc, p.endLoc);
        }
        for (const auto& v : activeSub->locals) {
            if (v.normName == w.norm) return makeLoc(v.loc, v.endLoc);
        }
    } else {
        for (const auto& v : outline.mainLocals) {
            if (v.normName == w.norm) return makeLoc(v.loc, v.endLoc);
        }
    }

    for (const auto& c : outline.consts) {
        if (c.normName == w.norm) return makeLoc(c.loc, c.endLoc);
    }
    for (const auto& sub : outline.subprograms) {
        if (sub.normName == w.norm) return makeLoc(sub.loc, sub.endLoc);
    }

    return nullptr;
}

json signatureHelpAt(const std::string& /*uri*/,
                     const std::string& source,
                     int lspLine,
                     int lspCharacter) {
    std::vector<std::string> lines = splitLines(source);
    if (lspLine < 0 || lspLine >= static_cast<int>(lines.size())) return nullptr;
    int cursorLine1 = lspLine + 1;
    int cursorCol1 = utf16OffsetToCodePointCol(lines[static_cast<size_t>(lspLine)], lspCharacter);

    std::vector<Token> toks;
    {
        DiagSession quiet(false);
        try {
            toks = lex(source);
        } catch (const CompileError&) {
            size_t lastNl = source.rfind('\n');
            if (lastNl == std::string::npos) return nullptr;
            try {
                toks = lex(source.substr(0, lastNl + 1));
            } catch (const CompileError&) {
                return nullptr;
            }
        }
    }

    struct CallFrame {
        size_t calleeTokIdx = 0;
        int commas = 0;
        int bracketDepth = 0;
        bool hasCallee = false;
    };
    std::vector<CallFrame> stack;

    for (size_t i = 0; i < toks.size() && toks[i].kind != Tok::Eof; ++i) {
        const Token& t = toks[i];
        if (t.loc.line > cursorLine1 ||
            (t.loc.line == cursorLine1 && t.loc.col >= cursorCol1)) {
            break;
        }
        if (t.kind == Tok::LParen) {
            CallFrame frame;
            if (i > 0 && toks[i - 1].kind == Tok::Ident) {
                frame.hasCallee = true;
                frame.calleeTokIdx = i - 1;
            } else if (i > 0 && (toks[i - 1].kind == Tok::KwEcrire || toks[i - 1].kind == Tok::KwLire)) {
                frame.hasCallee = true;
                frame.calleeTokIdx = i - 1;
            }
            stack.push_back(frame);
        } else if (t.kind == Tok::RParen) {
            if (!stack.empty()) stack.pop_back();
        } else if (t.kind == Tok::LBracket) {
            if (!stack.empty()) ++stack.back().bracketDepth;
        } else if (t.kind == Tok::RBracket) {
            if (!stack.empty() && stack.back().bracketDepth > 0) --stack.back().bracketDepth;
        } else if (t.kind == Tok::Comma) {
            if (!stack.empty() && stack.back().bracketDepth == 0) ++stack.back().commas;
        }
    }

    for (auto it = stack.rbegin(); it != stack.rend(); ++it) {
        if (!it->hasCallee) continue;
        const Token& calleeTok = toks[it->calleeTokIdx];
        if (calleeTok.kind == Tok::KwEcrire) {
            return json{
                {"signatures", json::array({
                    {{"label", "Ecrire(expr1, expr2, ...)"},
                     {"parameters", json::array({{{"label", "expr1, ..."}}})}}
                })},
                {"activeSignature", 0},
                {"activeParameter", 0},
            };
        }
        if (calleeTok.kind == Tok::KwLire) {
            return json{
                {"signatures", json::array({
                    {{"label", "Lire(var1, var2, ...)"},
                     {"parameters", json::array({{{"label", "var1, ..."}}})}}
                })},
                {"activeSignature", 0},
                {"activeParameter", 0},
            };
        }
        ParsedOutline outline = scanOutlineFromTokens(source);
        for (const auto& sub : outline.subprograms) {
            if (sub.normName == foldNorm(calleeTok.text)) {
                std::string label = sub.displayName + formatParams(sub.params);
                if (sub.isFunction && !sub.returnTypeStr.empty()) {
                    label += " : " + sub.returnTypeStr;
                }
                json paramsJson = json::array();
                for (const auto& p : sub.params) {
                    std::string pLabel = (p.byRef ? "Var " : "") + p.displayName +
                                         (p.typeStr.empty() ? "" : " : " + p.typeStr);
                    paramsJson.push_back({{"label", pLabel}});
                }
                int active = sub.params.empty()
                                 ? 0
                                 : std::min(it->commas, static_cast<int>(sub.params.size()) - 1);
                return json{
                    {"signatures", json::array({
                        {{"label", label}, {"parameters", paramsJson}}
                    })},
                    {"activeSignature", 0},
                    {"activeParameter", active},
                };
            }
        }
        if (const BuiltinDocInfo* bi = findBuiltinDoc(foldNorm(calleeTok.text).c_str())) {
            json paramsJson = json::array();
            std::string csv = bi->sigParamsCsv;
            size_t start = 0;
            while (start <= csv.size()) {
                size_t comma = csv.find(',', start);
                std::string item = (comma == std::string::npos) ? csv.substr(start) : csv.substr(start, comma - start);
                if (!item.empty()) paramsJson.push_back({{"label", item}});
                if (comma == std::string::npos) break;
                start = comma + 1;
            }
            int active = paramsJson.empty()
                             ? 0
                             : std::min(it->commas, static_cast<int>(paramsJson.size()) - 1);
            return json{
                {"signatures", json::array({
                    {{"label", bi->sigLabel}, {"parameters", paramsJson}}
                })},
                {"activeSignature", 0},
                {"activeParameter", active},
            };
        }
    }

    return nullptr;
}

} // namespace algo::lsp
