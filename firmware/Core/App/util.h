#ifndef UTIL_H
#define UTIL_H
#include "app_config.h"
char  *ftoa_s(char *buf, float v, int dec);         /* без printf с плавающей точкой */
float  atof_s(const char *s, bool *ok);              /* понимает запятую и точку */
bool   utf8_valid(const char *s);
void   cp1251_to_utf8(const char *in, char *out, int max);
void   cp866_to_utf8(const char *in, char *out, int max);  /* имена файлов FatFs */
void   str_trim(char *s);
#endif
