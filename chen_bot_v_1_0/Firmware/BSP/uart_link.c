/* Interrupt driven UART ring buffers.
 *
 * Two independent links (V3.0 architecture, CAN removed):
 *   USART1  PA9/PA10  -> PC debug link through a USB-UART bridge
 *   UART7   PE8/PE7   -> ATK-BLE02 transparent BLE module
 *
 * One byte per interrupt keeps the ISR short; the ring absorbs a burst and
 * reports overflow to the caller instead of losing bytes silently. DMA is
 * deliberately not used: at 115200 8N1 the interrupt path is sufficient and it
 * keeps D-Cache coherency out of the safety-relevant path.
 */
#include "board.h"
#include "board_config.h"
#include "features.h"
#include "profile.h"
#include "stm32h7xx_hal.h"
#include <string.h>

#define LINK_RING 256u
#define LINK_TXQ 192u
#define LINK_CHUNK 64u

typedef struct {
    UART_HandleTypeDef handle;
    IRQn_Type irq;
    uint8_t rx[LINK_RING];
    uint8_t txq[LINK_TXQ];
    uint8_t txbuf[LINK_CHUNK];
    volatile unsigned head, tail;
    volatile unsigned txh, txt;
    volatile bool txbusy, lost, ready;
    uint8_t byte;
} Link;

static Link pc_link;
static Link ble_link;

static bool link_start(Link *link, USART_TypeDef *instance, IRQn_Type irq, uint32_t baud)
{
    link->irq = irq;
    link->handle.Instance = instance;
    link->handle.Init.BaudRate = baud;
    link->handle.Init.WordLength = UART_WORDLENGTH_8B;
    link->handle.Init.StopBits = UART_STOPBITS_1;
    link->handle.Init.Parity = UART_PARITY_NONE;
    link->handle.Init.Mode = UART_MODE_TX_RX;
    link->handle.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    link->handle.Init.OverSampling = UART_OVERSAMPLING_16;
    link->handle.Init.ClockPrescaler = UART_PRESCALER_DIV1;
    if (HAL_UART_Init(&link->handle) != HAL_OK) return false;
    link->ready = HAL_UART_Receive_IT(&link->handle, &link->byte, 1u) == HAL_OK;
    if (link->ready) {
        HAL_NVIC_SetPriority(irq, 7u, 0u);
        HAL_NVIC_EnableIRQ(irq);
    }
    return link->ready;
}

static void link_irq(Link *link)
{
    HAL_UART_IRQHandler(&link->handle);
}

static void link_rx_complete(Link *link)
{
    if (link->handle.ErrorCode != HAL_UART_ERROR_NONE) {
        /* One framing/overrun error used to stop the receiver for ever. */
        link->lost = true;
        link->handle.ErrorCode = HAL_UART_ERROR_NONE;
        (void)HAL_UART_Receive_IT(&link->handle, &link->byte, 1u);
        return;
    }
    const unsigned next = (link->head + 1u) % LINK_RING;
    if (next == link->tail) link->lost = true;
    else {
        link->rx[link->head] = link->byte;
        link->head = next;
    }
    if (HAL_UART_Receive_IT(&link->handle, &link->byte, 1u) != HAL_OK) link->lost = true;
}

static void link_error(Link *link)
{
    link->lost = true;
    link->handle.ErrorCode = HAL_UART_ERROR_NONE;
    /* HAL leaves RX stopped after errors; restart it unconditionally. */
    if (HAL_UART_Receive_IT(&link->handle, &link->byte, 1u) != HAL_OK) {
        link->ready = false;
    }
}

static DeviceResult link_read(Link *link, uint8_t *out, unsigned capacity, unsigned *used)
{
    *used = 0u;
    if (!link->ready) return DEV_UNAVAILABLE;
    HAL_NVIC_DisableIRQ(link->irq);
    const bool lost = link->lost;
    if (lost) {
        link->tail = link->head;   /* drop the damaged burst */
        link->lost = false;
    }
    while (*used < capacity && link->tail != link->head) {
        out[(*used)++] = link->rx[link->tail];
        link->tail = (link->tail + 1u) % LINK_RING;
    }
    HAL_NVIC_EnableIRQ(link->irq);
    return lost ? DEV_IO : DEV_OK;
}

static void tx_kick(Link *link)
{
    if (link->txbusy || link->txh == link->txt) return;
    unsigned chunk = (link->txh >= link->txt) ? (link->txh - link->txt)
                                              : (LINK_TXQ - link->txt);
    if (chunk > LINK_CHUNK) chunk = LINK_CHUNK;
    memcpy(link->txbuf, &link->txq[link->txt], chunk);
    link->txt = (link->txt + chunk) % LINK_TXQ;
    link->txbusy = true;
    if (HAL_UART_Transmit_IT(&link->handle, link->txbuf, (uint16_t)chunk) != HAL_OK) {
        link->txbusy = false;
        link->lost = true;
    }
}

static DeviceResult link_write(Link *link, const uint8_t *data, unsigned length)
{
    if (!link->ready) return DEV_UNAVAILABLE;
    if (length == 0u || length > LINK_TXQ / 2u) return DEV_INVALID;

    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    const unsigned free_space = (link->txt + LINK_TXQ - link->txh - 1u) % LINK_TXQ;
    if (free_space < length) {
        if ((primask & 1u) == 0u) __enable_irq();
        return DEV_IO;           /* queue full: report instead of blocking */
    }
    for (unsigned i = 0; i < length; ++i) {
        link->txq[link->txh] = data[i];
        link->txh = (link->txh + 1u) % LINK_TXQ;
    }
    tx_kick(link);
    if ((primask & 1u) == 0u) __enable_irq();
    return DEV_OK;
}

/* --------------------------------------------------------------- adapters */

static DeviceResult pc_read(void *context, uint8_t *data, unsigned capacity, unsigned *used)
{
    (void)context;
    return link_read(&pc_link, data, capacity, used);
}

static DeviceResult pc_write(void *context, const uint8_t *data, unsigned length)
{
    (void)context;
    return link_write(&pc_link, data, length);
}

static DeviceResult ble_read(void *context, uint8_t *data, unsigned capacity, unsigned *used)
{
    (void)context;
    return link_read(&ble_link, data, capacity, used);
}

static DeviceResult ble_write(void *context, const uint8_t *data, unsigned length)
{
    (void)context;
    return link_write(&ble_link, data, length);
}

Transport board_pc_transport(void)
{
    const Transport t = {.context = NULL, .read = pc_read, .write = pc_write};
    return t;
}

Transport board_ble_transport(void)
{
    const Transport t = {.context = NULL, .read = ble_read, .write = ble_write};
    return t;
}

bool board_pc_ready(void) { return pc_link.ready; }
bool board_ble_ready(void) { return ble_link.ready; }

/* ATK-BLE02 / MW579 LINK pin: low while a central is connected. */
bool board_ble_linked(void)
{
    return HAL_GPIO_ReadPin(GPIOD, GPIO_PIN_14) == GPIO_PIN_RESET;
}

/* STA is the module's second status output; polarity follows the manual
 * (low while active). Reported for diagnostics only. */
bool board_ble_sta(void)
{
    return HAL_GPIO_ReadPin(GPIOD, GPIO_PIN_15) == GPIO_PIN_RESET;
}

#if CHEN_FEATURE_PC_UART
static bool pc_pins(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_USART1_CLK_ENABLE();
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_9 | GPIO_PIN_10;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    gpio.Alternate = GPIO_AF7_USART1;
    HAL_GPIO_Init(GPIOA, &gpio);
    return true;
}
#endif

#if CHEN_FEATURE_BLE
static bool ble_pins(void)
{
    __HAL_RCC_GPIOE_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_UART7_CLK_ENABLE();
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_7 | GPIO_PIN_8;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    gpio.Alternate = GPIO_AF7_UART7;
    HAL_GPIO_Init(GPIOE, &gpio);

    /* LINK is an output from the module: input, pulled up so an unplugged
     * module reads "not connected" instead of floating. */
    GPIO_InitTypeDef status = {0};
    status.Pin = GPIO_PIN_14 | GPIO_PIN_15;
    status.Mode = GPIO_MODE_INPUT;
    status.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOD, &status);
    return true;
}
#endif

bool board_links_init(void)
{
#if CHEN_FEATURE_PC_UART
    if (!pc_pins()) return false;
    if (!link_start(&pc_link, USART1, USART1_IRQn, CHEN_DEBUG_BAUD)) return false;
#endif
#if CHEN_FEATURE_BLE
    if (!ble_pins()) return false;
    if (!link_start(&ble_link, UART7, UART7_IRQn, CHEN_BLE_BAUD)) return false;
#endif
    return true;
}

void USART1_IRQHandler(void) { link_irq(&pc_link); }
void UART7_IRQHandler(void) { link_irq(&ble_link); }

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *uart)
{
    if (uart == &pc_link.handle) link_rx_complete(&pc_link);
    else if (uart == &ble_link.handle) link_rx_complete(&ble_link);
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *uart)
{
    if (uart == &pc_link.handle) {
        pc_link.txbusy = false;
        tx_kick(&pc_link);
    } else if (uart == &ble_link.handle) {
        ble_link.txbusy = false;
        tx_kick(&ble_link);
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart)
{
    if (uart == &pc_link.handle) link_error(&pc_link);
    else if (uart == &ble_link.handle) link_error(&ble_link);
}
