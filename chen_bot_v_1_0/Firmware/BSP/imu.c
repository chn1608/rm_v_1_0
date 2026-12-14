/* BMI088 over SPI2 on the DM-MC-Board02.
 *
 * Register level only: no attitude maths, no calibration, no fake angles. The
 * accelerometer and gyroscope are read once per control tick and published raw.
 * Every transfer has a millisecond timeout, so an unpopulated or miswired part
 * costs a few hundred microseconds at boot and then reports "absent".
 */
#include "imu.h"
#include "features.h"
#include "stm32h7xx_hal.h"

#if CHEN_FEATURE_IMU

#define IMU_TIMEOUT_MS 10u

/* Accelerometer registers */
#define ACC_CHIP_ID 0x00u
#define ACC_X_L 0x12u
#define ACC_TEMP_L 0x22u
#define ACC_CONF 0x40u
#define ACC_RANGE 0x41u
#define ACC_PWR_CONF 0x7Cu
#define ACC_PWR_CTRL 0x7Du
#define ACC_SOFTRESET 0x7Eu
/* Gyroscope registers */
#define GYRO_CHIP_ID 0x00u
#define GYRO_X_L 0x02u
#define GYRO_RANGE 0x0Fu
#define GYRO_BANDWIDTH 0x10u
#define GYRO_LPM1 0x11u
#define GYRO_SOFTRESET 0x14u

#define ACC_CHIP_ID_VALUE 0x1Eu
#define GYRO_CHIP_ID_VALUE 0x0Fu

static SPI_HandleTypeDef imu_spi;
static bool imu_ready;

static void cs_low(bool accel)
{
    HAL_GPIO_WritePin(GPIOC, accel ? GPIO_PIN_0 : GPIO_PIN_3, GPIO_PIN_RESET);
}

static void cs_high(bool accel)
{
    HAL_GPIO_WritePin(GPIOC, accel ? GPIO_PIN_0 : GPIO_PIN_3, GPIO_PIN_SET);
}

static bool spi_transfer(uint8_t *tx, uint8_t *rx, uint16_t length)
{
    return HAL_SPI_TransmitReceive(&imu_spi, tx, rx, length, IMU_TIMEOUT_MS) == HAL_OK;
}

/* The accelerometer needs one dummy byte after the address before data; the
 * gyroscope does not. Both are read-only transfers. */
static bool imu_read(bool accel, uint8_t address, uint8_t *data, uint16_t length)
{
    uint8_t tx[16] = {0};
    uint8_t rx[16] = {0};
    if ((unsigned)length + 2u > sizeof(tx)) return false;

    cs_low(accel);
    tx[0] = (uint8_t)(address | 0x80u);
    uint16_t count = (uint16_t)(length + 1u + (accel ? 1u : 0u));
    bool ok = spi_transfer(tx, rx, count);
    cs_high(accel);
    if (!ok) return false;

    const unsigned offset = accel ? 2u : 1u;
    for (unsigned i = 0; i < length; ++i) data[i] = rx[offset + i];
    return true;
}

static bool imu_write(bool accel, uint8_t address, uint8_t value)
{
    uint8_t tx[2] = {address, value};
    uint8_t rx[2] = {0};
    cs_low(accel);
    const bool ok = spi_transfer(tx, rx, 2u);
    cs_high(accel);
    return ok;
}

static void delay_ms(uint32_t ms)
{
    HAL_Delay(ms);
}

/* Write a register, then read it back. A register that did not take the value
 * means the part is not answering correctly; refusing to call the IMU "ready"
 * is more useful than publishing zero samples. */
static bool imu_write_verify(bool accel, uint8_t address, uint8_t value, uint8_t *id)
{
    if (!imu_write(accel, address, value)) return false;
    delay_ms(1);
    uint8_t read = 0u;
    if (!imu_read(accel, address, &read, 1u)) return false;
    if (id != NULL) *id = read;
    return read == value;
}

bool board_imu_init(void)
{
    imu_ready = false;

    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_SPI2_CLK_ENABLE();
    __HAL_RCC_SYSCFG_CLK_ENABLE();

    /* Select PLL1 Q as the SPI2 kernel clock, like the vendor BSP. Relying on
     * the reset default made the baud rate depend on an implicit setting. */
    RCC_PeriphCLKInitTypeDef spi_clock = {0};
    spi_clock.PeriphClockSelection = RCC_PERIPHCLK_SPI2;
    spi_clock.Spi123ClockSelection = RCC_SPI123CLKSOURCE_PLL;
    if (HAL_RCCEx_PeriphCLKConfig(&spi_clock) != HAL_OK) return false;

    /* PC2_C / PC3_C sit behind the analog switch. Clearing the two switch-open
     * bits keeps both pads on the digital side: PC2_C as SPI2 MISO, PC3 as the
     * gyroscope chip select. */
    SYSCFG->PMCR &= ~(SYSCFG_PMCR_PC2SO | SYSCFG_PMCR_PC3SO);

    GPIO_InitTypeDef af = {0};
    af.Mode = GPIO_MODE_AF_PP;
    af.Pull = GPIO_NOPULL;
    af.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    af.Alternate = GPIO_AF5_SPI2;
    af.Pin = GPIO_PIN_13;                       /* SPI2_SCK  */
    HAL_GPIO_Init(GPIOB, &af);
    af.Pin = GPIO_PIN_1 | GPIO_PIN_2;           /* MOSI, MISO (PC2_C) */
    HAL_GPIO_Init(GPIOC, &af);

    GPIO_InitTypeDef cs = {0};
    cs.Mode = GPIO_MODE_OUTPUT_PP;
    cs.Pull = GPIO_NOPULL;
    cs.Speed = GPIO_SPEED_FREQ_HIGH;
    cs.Pin = GPIO_PIN_0 | GPIO_PIN_3;           /* ACCEL_CS, GYRO_CS */
    HAL_GPIO_Init(GPIOC, &cs);
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_0 | GPIO_PIN_3, GPIO_PIN_SET);

    imu_spi.Instance = SPI2;
    imu_spi.Init.Mode = SPI_MODE_MASTER;
    imu_spi.Init.Direction = SPI_DIRECTION_2LINES;
    imu_spi.Init.DataSize = SPI_DATASIZE_8BIT;
    imu_spi.Init.CLKPolarity = SPI_POLARITY_HIGH;
    imu_spi.Init.CLKPhase = SPI_PHASE_2EDGE;
    imu_spi.Init.NSS = SPI_NSS_SOFT;
    imu_spi.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_16;   /* 120 MHz / 16 */
    imu_spi.Init.FirstBit = SPI_FIRSTBIT_MSB;
    imu_spi.Init.TIMode = SPI_TIMODE_DISABLE;
    imu_spi.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
    imu_spi.Init.CRCPolynomial = 7;
    imu_spi.Init.NSSPMode = SPI_NSS_PULSE_DISABLE;
    imu_spi.Init.NSSPolarity = SPI_NSS_POLARITY_LOW;
    imu_spi.Init.FifoThreshold = SPI_FIFO_THRESHOLD_01DATA;
    imu_spi.Init.TxCRCInitializationPattern = SPI_CRC_INITIALIZATION_ALL_ZERO_PATTERN;
    imu_spi.Init.RxCRCInitializationPattern = SPI_CRC_INITIALIZATION_ALL_ZERO_PATTERN;
    imu_spi.Init.MasterSSIdleness = SPI_MASTER_SS_IDLENESS_00CYCLE;
    imu_spi.Init.MasterInterDataIdleness = SPI_MASTER_INTERDATA_IDLENESS_00CYCLE;
    imu_spi.Init.MasterReceiverAutoSusp = SPI_MASTER_RX_AUTOSUSP_DISABLE;
    imu_spi.Init.MasterKeepIOState = SPI_MASTER_KEEP_IO_STATE_DISABLE;
    imu_spi.Init.IOSwap = SPI_IO_SWAP_DISABLE;
    if (HAL_SPI_Init(&imu_spi) != HAL_OK) return false;

    /* The accelerometer powers up in I2C mode and only selects SPI after CS is
     * toggled. Two dummy chip-ID reads come first, then the soft reset and an
     * 80 ms wait, then the ID is read twice again (vendor sequence). V1.5.0
     * wrote the reset first, so the part never left I2C mode. */
    uint8_t id = 0u;
    (void)imu_read(true, ACC_CHIP_ID, &id, 1u);
    delay_ms(1);
    (void)imu_read(true, ACC_CHIP_ID, &id, 1u);
    delay_ms(1);
    if (!imu_write(true, ACC_SOFTRESET, 0xB6u)) return false;
    delay_ms(80);
    (void)imu_read(true, ACC_CHIP_ID, &id, 1u);
    delay_ms(1);
    if (!imu_read(true, ACC_CHIP_ID, &id, 1u) || id != ACC_CHIP_ID_VALUE) return false;
    delay_ms(1);
    if (!imu_write_verify(true, ACC_PWR_CTRL, 0x04u, NULL)) return false;   /* accel on */
    if (!imu_write_verify(true, ACC_PWR_CONF, 0x00u, NULL)) return false;    /* active */
    if (!imu_write_verify(true, ACC_CONF, 0xA8u, NULL)) return false;        /* normal, 100 Hz */
    if (!imu_write_verify(true, ACC_RANGE, 0x01u, NULL)) return false;       /* +-6 g */
    delay_ms(5);

    /* Gyroscope: same double read before the reset; GYRO_BANDWIDTH bit 7 is a
     * mandatory 1 that V1.5.0 left clear (0x02 instead of 0x82). */
    (void)imu_read(false, GYRO_CHIP_ID, &id, 1u);
    delay_ms(1);
    (void)imu_read(false, GYRO_CHIP_ID, &id, 1u);
    delay_ms(1);
    if (!imu_write(false, GYRO_SOFTRESET, 0xB6u)) return false;
    delay_ms(80);
    (void)imu_read(false, GYRO_CHIP_ID, &id, 1u);
    delay_ms(1);
    if (!imu_read(false, GYRO_CHIP_ID, &id, 1u) || id != GYRO_CHIP_ID_VALUE) return false;
    delay_ms(1);
    if (!imu_write_verify(false, GYRO_RANGE, 0x01u, NULL)) return false;     /* +-1000 dps */
    if (!imu_write_verify(false, GYRO_BANDWIDTH, 0x82u, NULL)) return false; /* 1000 Hz / 116 Hz */
    if (!imu_write_verify(false, GYRO_LPM1, 0x00u, NULL)) return false;      /* normal mode */
    delay_ms(5);

    imu_ready = true;
    return true;
}

bool board_imu_ready(void) { return imu_ready; }

bool board_imu_read(BoardImu *out)
{
    if (out == NULL) return false;
    out->valid = false;
    if (!imu_ready) return false;

    uint8_t accel[6] = {0};
    uint8_t gyro[6] = {0};
    uint8_t temp[2] = {0};
    if (!imu_read(true, ACC_X_L, accel, 6u)) return false;
    if (!imu_read(true, ACC_TEMP_L, temp, 2u)) return false;
    if (!imu_read(false, GYRO_X_L, gyro, 6u)) return false;

    for (unsigned axis = 0; axis < 3u; ++axis) {
        out->accel[axis] = (int16_t)((uint16_t)accel[axis * 2u] |
                                     ((uint16_t)accel[axis * 2u + 1u] << 8));
        out->gyro[axis] = (int16_t)((uint16_t)gyro[axis * 2u] |
                                    ((uint16_t)gyro[axis * 2u + 1u] << 8));
    }
    /* 11 bit signed, 0.125 degC per count on the low 4 bits being zero. */
    const int16_t raw = (int16_t)(((uint16_t)temp[1] << 3) | ((uint16_t)temp[0] >> 5));
    out->temp_centi = (int16_t)(raw * 125 / 10);   /* 0.125 degC -> 0.01 degC */
    out->valid = true;
    return true;
}

#else

bool board_imu_init(void) { return false; }
bool board_imu_ready(void) { return false; }
bool board_imu_read(BoardImu *out)
{
    if (out != NULL) out->valid = false;
    return false;
}

#endif
