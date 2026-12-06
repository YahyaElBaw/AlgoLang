/* algo_rt.c - runtime library linked into every Algo program.
 * Input/output (Lire / Écrire), strings, and run-time error reporting. */
#include "algo_rt.h"
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#if defined(__GNUC__) || defined(__clang__)
__attribute__((constructor))
static void algo_win_utf8_init(void) {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
}
#endif
#endif

/* ------------------------------ Écrire ------------------------------ */

void algo_write_int(int64_t v) { printf("%lld", (long long)v); }
void algo_write_real(double v) { printf("%.15g", v); }
void algo_write_bool(int32_t v) { fputs(v ? "Vrai" : "Faux", stdout); }
void algo_write_char(int32_t c) { putchar(c); }
void algo_write_str(const char* s) { fputs(s ? s : "", stdout); }
void algo_write_newline(void) { putchar('\n'); fflush(stdout); }

/* ------------------------------- Lire ------------------------------- */

static void input_error(const char* expected) {
    fprintf(stderr, "erreur d'exécution : saisie invalide (%s attendu)\n", expected);
    exit(1);
}

/* Read one whitespace-separated word into a fixed buffer. */
static const char* read_word(void) {
    static char buf[256];
    if (scanf("%255s", buf) != 1) input_error("une valeur");
    return buf;
}

int64_t algo_read_int(void) {
    fflush(stdout);
    const char* w = read_word();
    char* end;
    long long v = strtoll(w, &end, 10);
    if (*end) input_error("un Entier");
    return v;
}

double algo_read_real(void) {
    fflush(stdout);
    char w[256];
    strncpy(w, read_word(), sizeof w - 1);
    w[sizeof w - 1] = 0;
    for (char* p = w; *p; ++p)
        if (*p == ',') *p = '.'; /* accept the French decimal comma: 3,14 */
    char* end;
    double v = strtod(w, &end);
    if (*end) input_error("un Réel");
    return v;
}

int32_t algo_read_bool(void) {
    fflush(stdout);
    char w[256];
    strncpy(w, read_word(), sizeof w - 1);
    w[sizeof w - 1] = 0;
    for (char* p = w; *p; ++p) *p = (char)tolower((unsigned char)*p);
    if (!strcmp(w, "vrai") || !strcmp(w, "1")) return 1;
    if (!strcmp(w, "faux") || !strcmp(w, "0")) return 0;
    input_error("Vrai ou Faux");
    return 0;
}

int32_t algo_read_char(void) {
    fflush(stdout);
    int c;
    do c = getchar(); while (c == ' ' || c == '\n' || c == '\t' || c == '\r');
    if (c == EOF) input_error("un Caractère");
    return c;
}

/* Reads the rest of the line (leading blanks skipped). The string is never freed. */
char* algo_read_str(void) {
    fflush(stdout);
    int c;
    do c = getchar(); while (c == ' ' || c == '\n' || c == '\t' || c == '\r');
    size_t cap = 32, len = 0;
    char* s = malloc(cap);
    if (!s) exit(2);
    while (c != EOF && c != '\n') {
        if (len + 1 == cap) {
            char* next = realloc(s, cap *= 2);
            if (!next) exit(2);
            s = next;
        }
        s[len++] = (char)c;
        c = getchar();
    }
    if (len && s[len - 1] == '\r') --len;
    s[len] = 0;
    return s;
}

/* ------------------------------ Chaînes ----------------------------- */

char* algo_str_concat(const char* a, const char* b) {
    a = a ? a : "";
    b = b ? b : "";
    size_t la = strlen(a), lb = strlen(b);
    char* s = malloc(la + lb + 1);
    if (!s) exit(2);
    memcpy(s, a, la);
    memcpy(s + la, b, lb + 1);
    return s;
}

/* long(ch): counts characters, not bytes ("élève" has 5). */
int64_t algo_str_len(const char* s) {
    int64_t n = 0;
    for (; s && *s; ++s)
        if (((unsigned char)*s & 0xC0) != 0x80) ++n; /* skip UTF-8 continuation bytes */
    return n;
}

int32_t algo_str_cmp(const char* a, const char* b) {
    return strcmp(a ? a : "", b ? b : "");
}

/* ------------------------ Fonctions prédéfinies --------------------- */

int64_t algo_abs_int(int64_t x) {
    return x < 0 ? -x : x;
}

double algo_abs_real(double x) {
    return fabs(x);
}

double algo_sqrt(double x) {
    if (x < 0.0) {
        fflush(stdout);
        fprintf(stderr, "erreur d'exécution : racine carrée d'un nombre négatif\n");
        exit(2);
    }
    return sqrt(x);
}

double algo_pow(double x, double y) {
    return pow(x, y);
}

int64_t algo_round(double x) {
    return (int64_t)llround(x);
}

int64_t algo_floor(double x) {
    return (int64_t)floor(x);
}

int64_t algo_trunc(double x) {
    return (int64_t)trunc(x);
}

int64_t algo_rand_range(int64_t lo, int64_t hi) {
    static int seeded = 0;
    if (lo > hi) {
        fflush(stdout);
        fprintf(stderr, "erreur d'exécution : bornes aléa [%lld..%lld] invalides\n",
                (long long)lo, (long long)hi);
        exit(2);
    }
    if (!seeded) {
        srand((unsigned)time(NULL));
        seeded = 1;
    }
    uint64_t span = (uint64_t)(hi - lo) + 1ULL;
    uint64_t r = ((uint64_t)(rand() & 0x7FFF) << 30) |
                 ((uint64_t)(rand() & 0x7FFF) << 15) |
                 (uint64_t)(rand() & 0x7FFF);
    return lo + (int64_t)(r % span);
}

double algo_sin(double x) { return sin(x); }
double algo_cos(double x) { return cos(x); }
double algo_tan(double x) { return tan(x); }
double algo_exp(double x) { return exp(x); }

double algo_ln(double x) {
    if (x <= 0.0) {
        fflush(stdout);
        fprintf(stderr, "erreur d'exécution : logarithme d'un nombre négatif ou nul\n");
        exit(2);
    }
    return log(x);
}

int32_t algo_chr(int64_t code) {
    if (code < 0 || code > 127) {
        fflush(stdout);
        fprintf(stderr, "erreur d'exécution : code ASCII %lld hors [0..127]\n", (long long)code);
        exit(2);
    }
    return (int32_t)code;
}

int32_t algo_upper_char(int32_t c) {
    return (c >= 'a' && c <= 'z') ? (c - 'a' + 'A') : c;
}

int32_t algo_lower_char(int32_t c) {
    return (c >= 'A' && c <= 'Z') ? (c - 'A' + 'a') : c;
}

char* algo_upper_str(const char* s) {
    if (!s) s = "";
    size_t len = strlen(s);
    char* out = malloc(len + 1);
    if (!out) exit(2);
    for (size_t i = 0; i < len; ++i) {
        unsigned char ch = (unsigned char)s[i];
        out[i] = (ch >= 'a' && ch <= 'z') ? (char)(ch - 'a' + 'A') : (char)ch;
    }
    out[len] = 0;
    return out;
}

char* algo_lower_str(const char* s) {
    if (!s) s = "";
    size_t len = strlen(s);
    char* out = malloc(len + 1);
    if (!out) exit(2);
    for (size_t i = 0; i < len; ++i) {
        unsigned char ch = (unsigned char)s[i];
        out[i] = (ch >= 'A' && ch <= 'Z') ? (char)(ch - 'A' + 'a') : (char)ch;
    }
    out[len] = 0;
    return out;
}

int64_t algo_str_pos(const char* sub, const char* s) {
    if (!sub) sub = "";
    if (!s) s = "";
    if (*sub == 0) return 1;
    const char* found = strstr(s, sub);
    if (!found) return 0;
    int64_t idx1 = 1;
    for (const char* p = s; p < found; ++p) {
        if (((unsigned char)*p & 0xC0) != 0x80) ++idx1;
    }
    return idx1;
}

char* algo_str_sub(const char* s, int64_t start1, int64_t count) {
    if (!s) s = "";
    if (count <= 0) {
        char* e = malloc(1);
        if (!e) exit(2);
        e[0] = 0;
        return e;
    }
    if (start1 < 1) {
        count -= (1 - start1);
        start1 = 1;
        if (count <= 0) {
            char* e = malloc(1);
            if (!e) exit(2);
            e[0] = 0;
            return e;
        }
    }
    const char* p = s;
    int64_t curChar = 1;
    while (*p && curChar < start1) {
        ++p;
        while (*p && (((unsigned char)*p & 0xC0) == 0x80)) ++p;
        ++curChar;
    }
    const char* begin = p;
    int64_t taken = 0;
    while (*p && taken < count) {
        ++p;
        while (*p && (((unsigned char)*p & 0xC0) == 0x80)) ++p;
        ++taken;
    }
    size_t nbytes = (size_t)(p - begin);
    char* out = malloc(nbytes + 1);
    if (!out) exit(2);
    memcpy(out, begin, nbytes);
    out[nbytes] = 0;
    return out;
}

static const char* utf8_char_at1(const char* s, int64_t idx1, int32_t line, size_t* outByteLen) {
    if (!s) s = "";
    int64_t len = algo_str_len(s);
    if (idx1 < 1 || idx1 > len) {
        fflush(stdout);
        fprintf(stderr, "erreur d'exécution (ligne %d) : indice %lld hors des bornes [1..%lld]\n",
                line, (long long)idx1, (long long)len);
        exit(2);
    }
    const char* p = s;
    for (int64_t k = 1; k < idx1; ++k) {
        ++p;
        while (*p && (((unsigned char)*p & 0xC0) == 0x80)) ++p;
    }
    const char* next = p + 1;
    while (*next && (((unsigned char)*next & 0xC0) == 0x80)) ++next;
    if (outByteLen) *outByteLen = (size_t)(next - p);
    return p;
}

int32_t algo_str_get(const char* s, int64_t idx1, int32_t line) {
    const char* p = utf8_char_at1(s, idx1, line, NULL);
    return (int32_t)(unsigned char)*p;
}

char* algo_str_set(const char* s, int64_t idx1, int32_t c, int32_t line) {
    if (!s) s = "";
    size_t cpLen = 0;
    const char* target = utf8_char_at1(s, idx1, line, &cpLen);
    size_t total = strlen(s);
    size_t prefix = (size_t)(target - s);
    size_t suffix = total - prefix - cpLen;
    char* out = malloc(prefix + 1 + suffix + 1);
    if (!out) exit(2);
    memcpy(out, s, prefix);
    out[prefix] = (char)c;
    memcpy(out + prefix + 1, target + cpLen, suffix + 1);
    return out;
}

char* algo_int_to_str(int64_t v) {
    char buf[32];
    snprintf(buf, sizeof buf, "%lld", (long long)v);
    char* out = malloc(strlen(buf) + 1);
    if (!out) exit(2);
    strcpy(out, buf);
    return out;
}

char* algo_real_to_str(double v) {
    char buf[64];
    snprintf(buf, sizeof buf, "%.15g", v);
    char* out = malloc(strlen(buf) + 1);
    if (!out) exit(2);
    strcpy(out, buf);
    return out;
}

static int parse_num_str(const char* s, double* outVal) {
    if (!s) return 0;
    while (*s && isspace((unsigned char)*s)) ++s;
    if (*s == 0) return 0;
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) --len;
    if (len == 0 || len >= 128) return 0;
    char norm[128];
    memcpy(norm, s, len);
    norm[len] = 0;
    for (size_t i = 0; i < len; ++i) {
        if (norm[i] == ',') norm[i] = '.';
    }
    char* end = NULL;
    double v = strtod(norm, &end);
    if (end != norm + len) return 0;
    if (outVal) *outVal = v;
    return 1;
}

int32_t algo_is_num(const char* s) {
    return parse_num_str(s, NULL) ? 1 : 0;
}

double algo_str_to_real(const char* s) {
    double v = 0.0;
    if (!parse_num_str(s, &v)) {
        fflush(stdout);
        fprintf(stderr, "erreur d'exécution : impossible de convertir « %s » en nombre\n", s ? s : "");
        exit(2);
    }
    return v;
}

/* -------------------------- Erreurs d'exécution --------------------- */

void algo_error_bounds(int64_t i, int64_t lo, int64_t hi, int32_t line) {
    fflush(stdout);
    fprintf(stderr, "erreur d'exécution (ligne %d) : indice %lld hors des bornes [%lld..%lld]\n",
            line, (long long)i, (long long)lo, (long long)hi);
    exit(2);
}

void algo_error_div_zero(int32_t line) {
    fflush(stdout);
    fprintf(stderr, "erreur d'exécution (ligne %d) : division par zéro\n", line);
    exit(2);
}

void algo_error_no_return(const char* fn, int32_t line) {
    fflush(stdout);
    fprintf(stderr, "erreur d'exécution : la fonction « %s » (ligne %d) s'est terminée sans « Retourner »\n",
            fn, line);
    exit(2);
}
