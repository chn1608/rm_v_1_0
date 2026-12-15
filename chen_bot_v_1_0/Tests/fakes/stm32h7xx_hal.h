#ifndef FAKE_STM32H7XX_HAL_H
#define FAKE_STM32H7XX_HAL_H
#include <stdint.h>
uint32_t HAL_GetTick(void);
void HAL_Delay(uint32_t ms);
#endif
