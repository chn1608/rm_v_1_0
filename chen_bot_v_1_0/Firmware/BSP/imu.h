#ifndef CHEN_BSP_IMU_H
#define CHEN_BSP_IMU_H
#include <stdbool.h>
#include <stdint.h>

/* BMI088 on the DM-MC-Board02 (SPI2).
 *
 * Pins come from the vendor board support package, not from a guess:
 *   SCK = PB13, MOSI = PC1, MISO = PC2_C, ACCEL_CS = PC0, GYRO_CS = PC3
 * PC2_C is behind the H7 analog switch, so the switch is closed for digital
 * use inside board_imu_init().
 *
 * The chip is only reported as present when both WHO_AM_I registers answer
 * (accelerometer 0x1E, gyroscope 0x0F). A missing or miswired part therefore
 * reads as "absent" instead of a stream of plausible zeros.
 */
typedef struct {
    int16_t accel[3];     /* raw counts, +-6 g range: 0.00183 g per count */
    int16_t gyro[3];      /* raw counts, +-1000 dps range: 0.0305 dps per count */
    int16_t temp_centi;   /* 0.01 degC */
    bool valid;
} BoardImu;

bool board_imu_init(void);
bool board_imu_ready(void);
bool board_imu_read(BoardImu *out);

#endif
