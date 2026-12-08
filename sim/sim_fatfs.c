#define SIM_FATFS_IMPL
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include "fatfs.h"
#include "usb_host.h"

char USBHPath[4] = "0:/";
FATFS USBHFatFS;
ApplicationTypeDef Appli_state = APPLICATION_IDLE;
const char *sim_usb_dir = "usb";

static void hp(char *o, const char *p) { snprintf(o, 512, "%s/%s", sim_usb_dir, p + 3); }

FRESULT f_mount(FATFS *fs, const char *p, int opt) { (void)fs; (void)p; (void)opt; return FR_OK; }
FRESULT f_open(FIL *fp, const char *p, int mode)
{
    char h[512]; hp(h, p);
    fp->f = fopen(h, (mode & FA_WRITE) ? "wb" : "rb");
    if (!fp->f) return FR_NO_FILE;
    fseek(fp->f, 0, SEEK_END); fp->size = ftell(fp->f); fseek(fp->f, 0, SEEK_SET);
    return FR_OK;
}
FRESULT f_close(FIL *fp) { if (fp->f) fclose(fp->f); fp->f = 0; return FR_OK; }
FRESULT f_read(FIL *fp, void *b, UINT n, UINT *r) { *r = (UINT)fread(b, 1, n, fp->f); return FR_OK; }
FRESULT f_write(FIL *fp, const void *b, UINT n, UINT *w) { *w = (UINT)fwrite(b, 1, n, fp->f); return FR_OK; }
FRESULT f_lseek(FIL *fp, long o) { fseek(fp->f, o, SEEK_SET); return FR_OK; }
char *f_gets(char *b, int n, FIL *fp) { return fgets(b, n, fp->f); }
FRESULT f_unlink(const char *p) { char h[512]; hp(h, p); return unlink(h) ? FR_NO_FILE : FR_OK; }
FRESULT f_stat(const char *p, FILINFO *fi) { char h[512]; struct stat st; hp(h, p); (void)fi; return stat(h, &st) ? FR_NO_FILE : FR_OK; }
FRESULT f_opendir(FFDIR *d, const char *p) { (void)p; d->d = opendir(sim_usb_dir); return d->d ? FR_OK : FR_NO_FILE; }
FRESULT f_readdir(FFDIR *d, FILINFO *fi)
{
    struct dirent *e;
    do { e = readdir(d->d); } while (e && e->d_name[0] == '.');
    if (!e) { fi->fname[0] = 0; return FR_OK; }
    strncpy(fi->fname, e->d_name, 255);
    fi->fattrib = e->d_type == DT_DIR ? AM_DIR : 0;
    return FR_OK;
}
FRESULT f_closedir(FFDIR *d) { closedir(d->d); return FR_OK; }
