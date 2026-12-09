#include "stm32f4xx_hal.h"

TIM_HandleTypeDef hal_tick_timer;

HAL_StatusTypeDef HAL_InitTick(uint32_t tick_priority)
{
    __HAL_RCC_TIM5_CLK_ENABLE();

    uint32_t timer_clock = HAL_RCC_GetPCLK1Freq();
    if (timer_clock != HAL_RCC_GetHCLKFreq()) {
        timer_clock *= 2u;
    }
    uint32_t prescaler = (timer_clock / 1000000u) - 1u;

    hal_tick_timer.Instance = TIM5;
    hal_tick_timer.Init.Prescaler = prescaler;
    hal_tick_timer.Init.CounterMode = TIM_COUNTERMODE_UP;
    hal_tick_timer.Init.Period = 999u;
    hal_tick_timer.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    hal_tick_timer.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    if (HAL_TIM_Base_Init(&hal_tick_timer) != HAL_OK) {
        return HAL_ERROR;
    }
    HAL_NVIC_SetPriority(TIM5_IRQn, tick_priority, 0u);
    HAL_NVIC_EnableIRQ(TIM5_IRQn);
    return HAL_TIM_Base_Start_IT(&hal_tick_timer);
}

void HAL_SuspendTick(void)
{
    __HAL_TIM_DISABLE_IT(&hal_tick_timer, TIM_IT_UPDATE);
}

void HAL_ResumeTick(void)
{
    __HAL_TIM_ENABLE_IT(&hal_tick_timer, TIM_IT_UPDATE);
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *timer)
{
    if (timer->Instance == TIM5) {
        HAL_IncTick();
    }
}
