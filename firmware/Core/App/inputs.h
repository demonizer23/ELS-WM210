#ifndef INPUTS_H
#define INPUTS_H
#include "hw.h"
uint32_t in_tick_1k(void);            /* возвращает новые нажатия */
uint32_t in_state(void);              /* текущее (после антидребезга) */
uint32_t in_take_ui(uint32_t mask);   /* события нажатия для интерфейса */
void     in_post_ui(uint32_t bits);
#endif
