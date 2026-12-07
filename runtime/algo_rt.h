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

int64_t algo_abs_int(int64_t x);
double algo_abs_real(double x);
double algo_sqrt(double x);
double algo_pow(double x, double y);
int64_t algo_round(double x);
int64_t algo_floor(double x);
int64_t algo_trunc(double x);
int64_t algo_min_int_arr(const int64_t* arr, int64_t count);
int64_t algo_max_int_arr(const int64_t* arr, int64_t count);
double algo_min_real_arr(const double* arr, int64_t count);
double algo_max_real_arr(const double* arr, int64_t count);
int64_t algo_rand_range(int64_t lo, int64_t hi);
double algo_sin(double x);
double algo_cos(double x);
double algo_tan(double x);
double algo_exp(double x);
double algo_ln(double x);

int32_t algo_chr(int64_t code);
int32_t algo_is_digit(int32_t c);
int32_t algo_is_alpha(int32_t c);
int32_t algo_upper_char(int32_t c);
int32_t algo_lower_char(int32_t c);
char* algo_upper_str(const char* s);
char* algo_lower_str(const char* s);
int64_t algo_str_pos(const char* sub, const char* s);
char* algo_str_sub(const char* s, int64_t start0, int64_t count);
char* algo_str_erase(const char* s, int64_t start0, int64_t count);
char* algo_str_insert(const char* s, const char* sub, int64_t pos0);
int32_t algo_str_get(const char* s, int64_t idx0, int32_t line);
int32_t algo_str_car(const char* s, int64_t idx0, int32_t line);
char* algo_str_set(const char* s, int64_t idx0, int32_t c, int32_t line);
char* algo_int_to_str(int64_t v);
char* algo_real_to_str(double v);
int32_t algo_is_num(const char* s);
double algo_str_to_real(const char* s);

void algo_error_bounds(int64_t i, int64_t lo, int64_t hi, int32_t line);
void algo_error_div_zero(int32_t line);
void algo_error_no_return(const char* fn, int32_t line);

#ifdef __cplusplus
}
#endif
