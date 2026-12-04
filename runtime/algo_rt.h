/* algo_rt.h - C runtime interface linked into Algo programs and the LLJIT host. */
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void algo_write_int(int64_t v);
void algo_write_real(double v);
void algo_write_bool(int32_t v);
void algo_write_char(int32_t c);
void algo_write_str(const char* s);
void algo_write_newline(void);

int64_t algo_read_int(void);
double algo_read_real(void);
int32_t algo_read_bool(void);
int32_t algo_read_char(void);
char* algo_read_str(void);

char* algo_str_concat(const char* a, const char* b);
int64_t algo_str_len(const char* s);
int32_t algo_str_cmp(const char* a, const char* b);

void algo_error_bounds(int64_t i, int64_t lo, int64_t hi, int32_t line);
void algo_error_div_zero(int32_t line);
void algo_error_no_return(const char* fn, int32_t line);

#ifdef __cplusplus
}
#endif
