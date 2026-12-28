#ifndef RXNANO_FS_MATH_H
#define RXNANO_FS_MATH_H
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
double floor(double x);
double trunc(double x);
double fmod(double x, double y);
double pow(double x, double y);
#endif
