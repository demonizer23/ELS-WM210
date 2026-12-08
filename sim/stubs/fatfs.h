/* Заглушка FatFs для ПК-симулятора: файлы берутся из каталога sim/usb */
#ifndef FATFS_STUB_H
#define FATFS_STUB_H
#include <stdio.h>
#include <stdint.h>
typedef unsigned int UINT;
typedef enum { FR_OK = 0, FR_DISK_ERR, FR_NO_FILE = 4 } FRESULT;
typedef struct { int dummy; } FATFS;
typedef struct { FILE *f; long size; } FIL;
typedef struct { void *d; } FFDIR;
#ifndef SIM_FATFS_IMPL
#define DIR FFDIR
#endif
typedef struct { char fname[256]; uint8_t fattrib; } FILINFO;
#define FA_READ 1
#define FA_WRITE 2
#define FA_CREATE_ALWAYS 8
#define AM_HID 2
#define AM_SYS 4
#define AM_DIR 16
#define f_size(fp) ((fp)->size)
extern char USBHPath[4];
extern FATFS USBHFatFS;
FRESULT f_mount(FATFS *fs, const char *p, int opt);
FRESULT f_open(FIL *fp, const char *p, int mode);
FRESULT f_close(FIL *fp);
FRESULT f_read(FIL *fp, void *b, UINT n, UINT *r);
FRESULT f_write(FIL *fp, const void *b, UINT n, UINT *w);
FRESULT f_lseek(FIL *fp, long ofs);
char   *f_gets(char *b, int n, FIL *fp);
FRESULT f_unlink(const char *p);
FRESULT f_stat(const char *p, FILINFO *fi);
FRESULT f_opendir(FFDIR *d, const char *p);
FRESULT f_readdir(FFDIR *d, FILINFO *fi);
FRESULT f_closedir(FFDIR *d);
#endif
