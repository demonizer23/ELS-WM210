#ifndef USBDISK_H
#define USBDISK_H
#include "app_config.h"
void        usb_init(void);
void        usb_poll(void);                 /* главный цикл: монтирование, обновление */
bool        usb_mounted(void);
int         usb_file_count(void);
const char *usb_file_name(int i);           /* UTF-8 для экрана */
bool        usb_run(const char *name);      /* запустить G-code */
void        usb_import(char *report, int n);
void        usb_export(char *report, int n);
#endif
