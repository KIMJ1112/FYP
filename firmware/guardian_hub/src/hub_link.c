#include "hub_link.h"

#include "app_tasks.h"
#include "sg_uart_stream.h"
#include "stm32f4xx_hal.h"

#include "FreeRTOS.h"
#include "queue.h"
#include "stream_buffer.h"
#include "task.h"

#include <string.h>

#define HUB_UART_RX_DMA_BYTES 512u
#define HUB_UART_RX_STREAM_BYTES 1024u
#define HUB_UART_TX_QUEUE_DEPTH 8u
#define HUB_UART_TX_FRAME_BYTES (SG_MAX_PACKET_BYTES + 3u)
#define HUB_UART_STEP_MAX_BYTES 256u
#define HUB_UART_IRQ_PRIORITY 6u

typedef struct {
    uint16_t length;
    uint8_t bytes[HUB_UART_TX_FRAME_BYTES];
} tx_frame_t;

static UART_HandleTypeDef huart1;
static DMA_HandleTypeDef hdma_usart1_rx;
static DMA_HandleTypeDef hdma_usart1_tx;
static uint8_t rx_dma_buffer[HUB_UART_RX_DMA_BYTES];
static tx_frame_t tx_active_frame;
static size_t rx_last_dma_position;
static StreamBufferHandle_t rx_stream;
static QueueHandle_t tx_queue;
static TaskHandle_t link_task_handle;
static sg_uart_stream_t uart_parser;
static hub_link_stats_t link_stats;
static volatile uint8_t rx_overflow_pending;
static volatile uint8_t rx_restart_pending;
static uint8_t rx_started;
static volatile uint8_t tx_dma_busy;

static void notify_link_task_from_isr(BaseType_t *higher_priority_task_woken)
{
    if (link_task_handle != NULL) {
        vTaskNotifyGiveFromISR(link_task_handle, higher_priority_task_woken);
    }
}

static void copy_dma_span(size_t start, size_t length,
                          BaseType_t *higher_priority_task_woken)
{
    if (length == 0u || rx_stream == NULL) {
        return;
    }
    size_t accepted = xStreamBufferSendFromISR(
        rx_stream, &rx_dma_buffer[start], length, higher_priority_task_woken);
    UBaseType_t interrupt_mask = taskENTER_CRITICAL_FROM_ISR();
    link_stats.rx_bytes += (uint32_t)accepted;
    if (accepted != length) {
        rx_overflow_pending = 1u;
        ++link_stats.rx_overflows;
    }
    taskEXIT_CRITICAL_FROM_ISR(interrupt_mask);
}

static void account_dma_position(size_t position)
{
    BaseType_t higher_priority_task_woken = pdFALSE;
    if (position >= HUB_UART_RX_DMA_BYTES) {
        copy_dma_span(rx_last_dma_position,
                      HUB_UART_RX_DMA_BYTES - rx_last_dma_position,
                      &higher_priority_task_woken);
        rx_last_dma_position = 0u;
    } else if (position > rx_last_dma_position) {
        copy_dma_span(rx_last_dma_position, position - rx_last_dma_position,
                      &higher_priority_task_woken);
        rx_last_dma_position = position;
    } else if (position < rx_last_dma_position) {
        copy_dma_span(rx_last_dma_position,
                      HUB_UART_RX_DMA_BYTES - rx_last_dma_position,
                      &higher_priority_task_woken);
        copy_dma_span(0u, position, &higher_priority_task_woken);
        rx_last_dma_position = position;
    }
    notify_link_task_from_isr(&higher_priority_task_woken);
    portYIELD_FROM_ISR(higher_priority_task_woken);
}

static void receive_packet(const sg_packet_t *packet,
                           const uint8_t *payload, void *context)
{
    (void)context;
    taskENTER_CRITICAL();
    ++link_stats.rx_frames;
    taskEXIT_CRITICAL();
    (void)packet;
    (void)payload;
}

int hub_link_init(void)
{
    rx_stream = xStreamBufferCreate(HUB_UART_RX_STREAM_BYTES, 1u);
    tx_queue = xQueueCreate(HUB_UART_TX_QUEUE_DEPTH, sizeof(tx_frame_t));
    if (rx_stream == NULL || tx_queue == NULL) {
        return 0;
    }
    sg_uart_stream_init(&uart_parser);

    huart1.Instance = USART1;
    huart1.Init.BaudRate = SG_UART_BAUD;
    huart1.Init.WordLength = UART_WORDLENGTH_8B;
    huart1.Init.StopBits = UART_STOPBITS_1;
    huart1.Init.Parity = UART_PARITY_NONE;
    huart1.Init.Mode = UART_MODE_TX_RX;
    huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart1.Init.OverSampling = UART_OVERSAMPLING_16;
    if (HAL_UART_Init(&huart1) != HAL_OK) {
        return 0;
    }
    return 1;
}

int hub_link_send_packet(const uint8_t *packet, size_t packet_length)
{
    if (packet == NULL || packet_length == 0u ||
        packet_length > SG_MAX_PACKET_BYTES || tx_queue == NULL) {
        return 0;
    }
    sg_packet_t decoded;
    const uint8_t *payload = NULL;
    if (sg_packet_decode(packet, packet_length, &decoded, &payload) != SG_WIRE_OK) {
        return 0;
    }
    (void)payload;

    tx_frame_t frame = {0};
    size_t encoded_length = 0u;
    if (sg_uart_encode(packet, packet_length, frame.bytes, sizeof(frame.bytes),
                       &encoded_length) != SG_WIRE_OK ||
        encoded_length > UINT16_MAX) {
        return 0;
    }
    frame.length = (uint16_t)encoded_length;
    if (xQueueSend(tx_queue, &frame, 0u) != pdPASS) {
        taskENTER_CRITICAL();
        ++link_stats.tx_drops;
        taskEXIT_CRITICAL();
        return 0;
    }
    if (link_task_handle != NULL) {
        xTaskNotifyGive(link_task_handle);
    }
    return 1;
}

void hub_link_step(void)
{
    link_task_handle = xTaskGetCurrentTaskHandle();

    if (rx_started == 0u) {
        rx_last_dma_position = 0u;
        if (HAL_UARTEx_ReceiveToIdle_DMA(&huart1, rx_dma_buffer,
                                         sizeof(rx_dma_buffer)) == HAL_OK) {
            rx_started = 1u;
        } else {
            taskENTER_CRITICAL();
            ++link_stats.uart_errors;
            taskEXIT_CRITICAL();
            return;
        }
    }

    if (rx_overflow_pending != 0u) {
        taskENTER_CRITICAL();
        rx_overflow_pending = 0u;
        taskEXIT_CRITICAL();
        (void)xStreamBufferReset(rx_stream);
        uart_parser.encoded_length = 0u;
        uart_parser.discard_until_delimiter = 1u;
    }

    if (rx_restart_pending != 0u) {
        rx_restart_pending = 0u;
        (void)HAL_UART_DMAStop(&huart1);
        rx_last_dma_position = 0u;
        if (HAL_UARTEx_ReceiveToIdle_DMA(&huart1, rx_dma_buffer,
                                         sizeof(rx_dma_buffer)) == HAL_OK) {
            rx_started = 1u;
            taskENTER_CRITICAL();
            ++link_stats.rx_restarts;
            taskEXIT_CRITICAL();
        } else {
            rx_started = 0u;
            taskENTER_CRITICAL();
            ++link_stats.uart_errors;
            taskEXIT_CRITICAL();
        }
    }

    uint8_t input[HUB_UART_STEP_MAX_BYTES];
    size_t remaining = HUB_UART_STEP_MAX_BYTES;
    while (remaining != 0u) {
        size_t count = xStreamBufferReceive(rx_stream, input, sizeof(input), 0u);
        if (count == 0u) {
            break;
        }
        sg_uart_stream_feed(&uart_parser, input, count, receive_packet, NULL);
        remaining -= count;
    }
    if (xStreamBufferBytesAvailable(rx_stream) != 0u) {
        xTaskNotifyGive(link_task_handle);
    }

    taskENTER_CRITICAL();
    link_stats.rx_malformed_frames = uart_parser.stats.malformed_frames;
    link_stats.rx_oversized_frames = uart_parser.stats.oversized_frames;
    taskEXIT_CRITICAL();

    if (tx_dma_busy == 0u && tx_queue != NULL) {
        if (xQueueReceive(tx_queue, &tx_active_frame, 0u) == pdPASS) {
            tx_dma_busy = 1u;
            if (HAL_UART_Transmit_DMA(&huart1, tx_active_frame.bytes,
                                      tx_active_frame.length) != HAL_OK) {
                tx_dma_busy = 0u;
                taskENTER_CRITICAL();
                ++link_stats.uart_errors;
                ++link_stats.tx_drops;
                taskEXIT_CRITICAL();
            }
        }
    }
}

void hub_link_get_stats(hub_link_stats_t *stats)
{
    if (stats == NULL) {
        return;
    }
    taskENTER_CRITICAL();
    *stats = link_stats;
    taskEXIT_CRITICAL();
}

void HAL_UART_MspInit(UART_HandleTypeDef *uart)
{
    if (uart->Instance != USART1) {
        return;
    }

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_USART1_CLK_ENABLE();
    __HAL_RCC_DMA2_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_9 | GPIO_PIN_10;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF7_USART1;
    HAL_GPIO_Init(GPIOA, &gpio);

    hdma_usart1_rx.Instance = DMA2_Stream2;
    hdma_usart1_rx.Init.Channel = DMA_CHANNEL_4;
    hdma_usart1_rx.Init.Direction = DMA_PERIPH_TO_MEMORY;
    hdma_usart1_rx.Init.PeriphInc = DMA_PINC_DISABLE;
    hdma_usart1_rx.Init.MemInc = DMA_MINC_ENABLE;
    hdma_usart1_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    hdma_usart1_rx.Init.MemDataAlignment = DMA_MDATAALIGN_BYTE;
    hdma_usart1_rx.Init.Mode = DMA_CIRCULAR;
    hdma_usart1_rx.Init.Priority = DMA_PRIORITY_HIGH;
    hdma_usart1_rx.Init.FIFOMode = DMA_FIFOMODE_DISABLE;
    if (HAL_DMA_Init(&hdma_usart1_rx) != HAL_OK) {
        Error_Handler();
    }
    __HAL_LINKDMA(uart, hdmarx, hdma_usart1_rx);

    hdma_usart1_tx.Instance = DMA2_Stream7;
    hdma_usart1_tx.Init.Channel = DMA_CHANNEL_4;
    hdma_usart1_tx.Init.Direction = DMA_MEMORY_TO_PERIPH;
    hdma_usart1_tx.Init.PeriphInc = DMA_PINC_DISABLE;
    hdma_usart1_tx.Init.MemInc = DMA_MINC_ENABLE;
    hdma_usart1_tx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    hdma_usart1_tx.Init.MemDataAlignment = DMA_MDATAALIGN_BYTE;
    hdma_usart1_tx.Init.Mode = DMA_NORMAL;
    hdma_usart1_tx.Init.Priority = DMA_PRIORITY_HIGH;
    hdma_usart1_tx.Init.FIFOMode = DMA_FIFOMODE_DISABLE;
    if (HAL_DMA_Init(&hdma_usart1_tx) != HAL_OK) {
        Error_Handler();
    }
    __HAL_LINKDMA(uart, hdmatx, hdma_usart1_tx);

    HAL_NVIC_SetPriority(DMA2_Stream2_IRQn, HUB_UART_IRQ_PRIORITY, 0u);
    HAL_NVIC_EnableIRQ(DMA2_Stream2_IRQn);
    HAL_NVIC_SetPriority(DMA2_Stream7_IRQn, HUB_UART_IRQ_PRIORITY, 0u);
    HAL_NVIC_EnableIRQ(DMA2_Stream7_IRQn);
    HAL_NVIC_SetPriority(USART1_IRQn, HUB_UART_IRQ_PRIORITY, 0u);
    HAL_NVIC_EnableIRQ(USART1_IRQn);
}

void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *uart, uint16_t size)
{
    if (uart->Instance == USART1) {
        account_dma_position(size);
    }
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *uart)
{
    if (uart->Instance == USART1) {
        tx_dma_busy = 0u;
        UBaseType_t interrupt_mask = taskENTER_CRITICAL_FROM_ISR();
        ++link_stats.tx_frames;
        taskEXIT_CRITICAL_FROM_ISR(interrupt_mask);
        BaseType_t higher_priority_task_woken = pdFALSE;
        notify_link_task_from_isr(&higher_priority_task_woken);
        portYIELD_FROM_ISR(higher_priority_task_woken);
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart)
{
    if (uart->Instance == USART1) {
        rx_restart_pending = 1u;
        tx_dma_busy = 0u;
        UBaseType_t interrupt_mask = taskENTER_CRITICAL_FROM_ISR();
        ++link_stats.uart_errors;
        taskEXIT_CRITICAL_FROM_ISR(interrupt_mask);
        BaseType_t higher_priority_task_woken = pdFALSE;
        notify_link_task_from_isr(&higher_priority_task_woken);
        portYIELD_FROM_ISR(higher_priority_task_woken);
    }
}

void hub_link_uart1_irq(void)
{
    HAL_UART_IRQHandler(&huart1);
}

void hub_link_rx_dma_irq(void)
{
    HAL_DMA_IRQHandler(&hdma_usart1_rx);
}

void hub_link_tx_dma_irq(void)
{
    HAL_DMA_IRQHandler(&hdma_usart1_tx);
}
