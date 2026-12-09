#include "stm32f4xx_hal.h"
#include "hub_link.h"

extern TIM_HandleTypeDef hal_tick_timer;

void TIM5_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&hal_tick_timer);
}

void USART1_IRQHandler(void)
{
    hub_link_uart1_irq();
}

void DMA2_Stream2_IRQHandler(void)
{
    hub_link_rx_dma_irq();
}

void DMA2_Stream7_IRQHandler(void)
{
    hub_link_tx_dma_irq();
}
