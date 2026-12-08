#ifndef W25Q_H
#define W25Q_H
#include "app_config.h"
uint32_t w25_id(void);
void     w25_read(uint32_t addr, void *buf, uint32_t len);
void     w25_write(uint32_t addr, const void *buf, uint32_t len); /* область должна быть стёрта */
void     w25_erase4k(uint32_t addr);
void     w25_erase64k(uint32_t addr);
#endif
