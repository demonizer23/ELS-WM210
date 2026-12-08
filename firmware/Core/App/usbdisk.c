/* Флешка (USB Host MSC + FatFs из CubeMX).
 * При подключении: если в корне есть ELS_FW.BIN — прошивка копируется в W25Q64, проверяется CRC,
 * файл удаляется с флешки, МК перезагружается, загрузчик переписывает внутреннюю флеш.
 * Иначе открывается окно ЧПУ со списком программ. */
#include <string.h>
#include <stdio.h>
#include "usbdisk.h"
#include "fatfs.h"
#include "usb_host.h"
#include "config.h"
#include "catalog_io.h"
#include "gcode.h"
#include "ops.h"
#include "spindle.h"
#include "ui.h"
#include "util.h"
#include "w25q.h"
#include "motion.h"
#include "hw.h"
#include "app.h"

extern ApplicationTypeDef Appli_state;

#define MAX_FILES 40
static bool  mounted, fw_pending, fw_warned;
static char  raw_name[MAX_FILES][40];
static char  disp_name[MAX_FILES][48];
static int   nfiles;
static FIL   fil;
static bool  gc_file_open;
static uint8_t buf[4096];

static void path(char *out, const char *name) { snprintf(out, 64, "%s%s", USBHPath, name); }

static bool ext_ok(const char *n)
{
    const char *d = strrchr(n, '.');
    if (!d) return false;
    char e[8];
    int i = 0;
    for (d++; *d && i < 7; d++) e[i++] = (char)(*d >= 'A' && *d <= 'Z' ? *d + 32 : *d);
    e[i] = 0;
    return !strcmp(e, "nc") || !strcmp(e, "ngc") || !strcmp(e, "gcode") || !strcmp(e, "tap") ||
           !strcmp(e, "cnc") || !strcmp(e, "gc");
}

static void scan(void)
{
    DIR d;
    FILINFO fi;
    nfiles = 0;
    if (f_opendir(&d, USBHPath) != FR_OK) return;
    while (nfiles < MAX_FILES && f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
        if (fi.fattrib & (AM_DIR | AM_HID | AM_SYS)) continue;
        if (!ext_ok(fi.fname)) continue;
        strncpy(raw_name[nfiles], fi.fname, sizeof raw_name[0] - 1);
        cp866_to_utf8(fi.fname, disp_name[nfiles], sizeof disp_name[0]);
        nfiles++;
    }
    f_closedir(&d);
}

void usb_init(void) { mounted = false; nfiles = 0; }
bool usb_mounted(void) { return mounted; }
int  usb_file_count(void) { return nfiles; }
const char *usb_file_name(int i) { return (i >= 0 && i < nfiles) ? disp_name[i] : ""; }

/* ---------- G-code ---------- */
static int gc_reader(char *b, int max)
{
    if (!gc_file_open || !mounted) return -1;
    if (!f_gets(b, max, &fil)) { f_close(&fil); gc_file_open = false; return -1; }
    return (int)strlen(b);
}

bool usb_run(const char *name)
{
    int i;
    for (i = 0; i < nfiles; i++) if (!strcmp(disp_name[i], name)) break;
    if (i >= nfiles) return false;
    char p[64];
    path(p, raw_name[i]);
    if (gc_file_open) { f_close(&fil); gc_file_open = false; }
    if (f_open(&fil, p, FA_READ) != FR_OK) return false;
    gc_file_open = true;
    if (!gc_start(gc_reader, name)) { f_close(&fil); gc_file_open = false; return false; }
    return true;
}

/* ---------- импорт / экспорт ---------- */
static int f_reader(void *ctx, char *b, int max)
{
    if (!f_gets(b, max, (FIL *)ctx)) return -1;
    return (int)strlen(b);
}
static void f_writer(void *ctx, const char *s)
{
    UINT w;
    f_write((FIL *)ctx, s, (UINT)strlen(s), &w);
}

void usb_import(char *rep, int n)
{
    FIL f;
    char p[64];
    int a = -2, b = -2, c = -2;
    if (gc_active()) { snprintf(rep, (size_t)n, "Сначала остановите программу"); return; }
    path(p, USB_MAT_FILE);
    if (f_open(&f, p, FA_READ) == FR_OK) { a = cat_import_mat(f_reader, &f); f_close(&f); }
    path(p, USB_OPS_FILE);
    if (f_open(&f, p, FA_READ) == FR_OK) { b = cat_import_ops(f_reader, &f); f_close(&f); }
    path(p, USB_SET_FILE);
    if (f_open(&f, p, FA_READ) == FR_OK) { c = cat_import_ini(f_reader, &f); f_close(&f); }
    if (a == -2 && b == -2 && c == -2) { snprintf(rep, (size_t)n, "На флешке нет materials.csv, operations.csv, settings.ini"); return; }
    if (g_rt.mat >= g_cfg.nmat) g_rt.mat = 0;
    g_rt.op = -1;
    mot_init();
    cfg_save();
    snprintf(rep, (size_t)n, "Загружено: материалов %d, операций %d, параметров %d", a < 0 ? 0 : a, b < 0 ? 0 : b, c < 0 ? 0 : c);
}

void usb_export(char *rep, int n)
{
    FIL f;
    char p[64];
    int ok = 0;
    path(p, USB_MAT_FILE);
    if (f_open(&f, p, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK) { cat_export_mat(f_writer, &f); f_close(&f); ok++; }
    path(p, USB_OPS_FILE);
    if (f_open(&f, p, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK) { cat_export_ops(f_writer, &f); f_close(&f); ok++; }
    path(p, USB_SET_FILE);
    if (f_open(&f, p, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK) { cat_export_ini(f_writer, &f); f_close(&f); ok++; }
    snprintf(rep, (size_t)n, ok == 3 ? "Сохранено на флешку: materials.csv, operations.csv, settings.ini"
                                     : "Ошибка записи на флешку");
}

/* ---------- обновление прошивки ---------- */
typedef struct { uint32_t magic, size, crc, state; } fw_hdr_t;

static void fw_fail(const char *m)
{
    ui_progress("Обновление", m, -1);
    hw_delay_ms(3000);
}

static void do_update(void)
{
    char p[64], s[48];
    FIL f;
    UINT r;
    path(p, USB_FW_FILE);
    if (f_open(&f, p, FA_READ) != FR_OK) { fw_fail("Не открыть ELS_FW.BIN"); return; }
    uint32_t size = (uint32_t)f_size(&f);
    if (size < 1024 || size > APP_MAX_SIZE) { f_close(&f); fw_fail("Неверный размер файла"); return; }
    uint32_t vec[2];
    if (f_read(&f, vec, 8, &r) != FR_OK || r != 8 ||
        (vec[0] & 0xFFF00000u) != 0x20000000u || vec[1] < APP_ADDR || vec[1] >= APP_ADDR + APP_MAX_SIZE) {
        f_close(&f); fw_fail("Файл не похож на прошивку ELS"); return;
    }
    f_lseek(&f, 0);

    ui_progress("Обновление", "Стирание буфера…", 0);
    w25_erase4k(FLASH_FW_HDR);
    for (uint32_t a = 0; a < size; a += 0x10000) w25_erase64k(FLASH_FW_IMG + a);

    uint32_t crc = 0, done = 0;
    while (done < size) {
        uint32_t n = size - done > sizeof buf ? sizeof buf : size - done;
        if (f_read(&f, buf, n, &r) != FR_OK || r != n) { f_close(&f); fw_fail("Ошибка чтения флешки"); return; }
        crc = crc32_update(crc, buf, n);
        w25_write(FLASH_FW_IMG + done, buf, n);
        done += n;
        snprintf(s, sizeof s, "Копирование %lu / %lu КБ", (unsigned long)(done >> 10), (unsigned long)(size >> 10));
        ui_progress("Обновление", s, (int)(done * 90 / size));
    }
    f_close(&f);

    uint32_t crc2 = 0;
    for (uint32_t a = 0; a < size; a += sizeof buf) {
        uint32_t n = size - a > sizeof buf ? sizeof buf : size - a;
        w25_read(FLASH_FW_IMG + a, buf, n);
        crc2 = crc32_update(crc2, buf, n);
    }
    if (crc2 != crc) { fw_fail("Ошибка проверки буфера W25Q64"); return; }

    fw_hdr_t h = { FW_MAGIC, size, crc, FW_STATE_PENDING };
    w25_write(FLASH_FW_HDR, &h, sizeof h);

    ui_progress("Обновление", "Удаление файла с флешки…", 95);
    f_unlink(p);
    f_mount(0, USBHPath, 0);
    mounted = false;
    ui_progress("Обновление", "Перезагрузка, загрузчик запишет прошивку", 100);
    hw_delay_ms(800);
    hw_reset();
}

void usb_poll(void)
{
    bool ready = Appli_state == APPLICATION_READY;
    if (!mounted && ready) {
        if (f_mount(&USBHFatFS, USBHPath, 1) == FR_OK) {
            mounted = true;
            scan();
            FILINFO fi;
            char p[64];
            path(p, USB_FW_FILE);
            fw_pending = f_stat(p, &fi) == FR_OK;
            fw_warned = false;
            if (!fw_pending && !ops_moving() && !gc_active()) ui_goto(SCR_CNC);
        }
    } else if (mounted && !ready) {
        mounted = false;
        nfiles = 0;
        fw_pending = false;
        if (gc_file_open) { gc_file_open = false; }
        if (gc_active()) gc_abort();       /* флешку вынули во время программы */
        f_mount(0, USBHPath, 0);
    }
    if (mounted && fw_pending) {
        if (sp_running() || ops_moving() || gc_active()) {
            if (!fw_warned) { ui_message("Найдена прошивка ELS_FW.BIN. Остановите шпиндель — обновление начнётся"); fw_warned = true; }
        } else {
            fw_pending = false;
            do_update();
        }
    }
}
