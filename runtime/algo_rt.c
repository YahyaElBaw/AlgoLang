/* algo_rt.c - runtime library linked into every Algo program.
 * Input/output (Lire / Écrire), strings, and run-time error reporting. */
#include "algo_rt.h"
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
