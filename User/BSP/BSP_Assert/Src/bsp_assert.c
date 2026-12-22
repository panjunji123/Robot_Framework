#include "bsp_assert.h"
#include "FreeRTOS.h"
#include "task.h"
#include "stm32h7xx.h"    /* __NOP / __BKPT / NVIC_SystemReset */

void BSP_Assert_Failed(const char* file, int line,
                       const char* expr, const char* msg)
{
    /* 记录：串口 / RTT / 存 flash，按你的工程替换 */
    /* printf("[ASSERT] %s:%d `%s`  %s\r\n", file, line, expr, msg); */

    taskDISABLE_INTERRUPTS();

#if   BSP_ASSERT_ACTION == BSP_ASSERT_ACTION_HALT
    for (;;) { __NOP(); }
#elif BSP_ASSERT_ACTION == BSP_ASSERT_ACTION_BREAK
    __BKPT(0);
    for (;;) { __NOP(); }
#elif BSP_ASSERT_ACTION == BSP_ASSERT_ACTION_RESET
    NVIC_SystemReset();
    for (;;) { __NOP(); }
#else
    taskENABLE_INTERRUPTS();
    (void)file; (void)line; (void)expr; (void)msg;
#endif
}