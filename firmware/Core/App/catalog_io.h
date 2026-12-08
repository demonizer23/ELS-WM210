/* Импорт/экспорт каталога в CSV (разделитель ';', UTF-8 или Windows-1251) и settings.ini */
#ifndef CATALOG_IO_H
#define CATALOG_IO_H
#include "app_config.h"
typedef int  (*lread_t)(void *ctx, char *buf, int max);   /* -1 — конец */
typedef void (*lwrite_t)(void *ctx, const char *s);
int  cat_import_mat(lread_t rd, void *ctx);   /* число строк или -1 */
int  cat_import_ops(lread_t rd, void *ctx);
int  cat_import_ini(lread_t rd, void *ctx);
void cat_export_mat(lwrite_t wr, void *ctx);
void cat_export_ops(lwrite_t wr, void *ctx);
void cat_export_ini(lwrite_t wr, void *ctx);
#endif
