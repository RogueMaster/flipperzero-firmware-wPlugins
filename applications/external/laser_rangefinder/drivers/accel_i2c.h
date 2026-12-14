#pragma once

#include <stdbool.h>
#include <stdint.h>

/**
 * 可选外置加速度计，使用 Flipper 外部 I2C：PC0=SCL，PC1=SDA。
 * 供电及逻辑电平为 3.3 V，需合适的 SDA/SCL 上拉；CS 接高。
 * 先查 U1 (SA0 低，0x18)，再查 U2 QMI8658C (SA0 高，0x6A)。
 * LIS3DH 的 WHO_AM_I=0x33；SC7A20 常用候选值为 0x11，必须实测。
 * 仅凭 0x11 不能保证型号或寄存器兼容；允许候选前，须确认实物的
 * CTRL1/CTRL4、STATUS、输出字节序、连续读及12位左对齐格式均兼容。
 * 不分配内存、不自动重试、不等待采样完成；同一上下文应由单线程使用。
 */
#define ACCEL_QMI8658C_ID         0x05U
#define ACCEL_I2C_AVERAGE_SAMPLES 8U

bool accel_i2c_has_qmi(void);

typedef struct {
    /* 最新一次成功读取的芯片原始计数。U1 为 1000 LSB/g，U2 为 16384 LSB/g。 */
    int16_t raw_x;
    int16_t raw_y;
    int16_t raw_z;
    /* 最近最多8个有效样本的均值，单位 g；启动时除以实际样本数。 */
    float x_g;
    float y_g;
    float z_g;
    /* 单位度：pitch=atan2(-X,sqrt(Y²+Z²))，roll=atan2(Y,Z)。
     * 平放且 Z 向上时约为0；测距轴须沿 +X，抬头时 X 重力读数为负。
     * 安装方向不同须由应用变换轴；运动加速度及自由落体会使倾角失真。
     */
    float pitch_deg;
    float roll_deg;
} AccelI2cSample;

typedef struct {
    /* 内部状态由驱动维护，调用方只分配，不直接修改。 */
    bool initialized;
    bool gyro_enabled;
    bool identified; /* 已确认型号；休眠成功后释放，失败时保留以允许重试。 */
    uint8_t who_am_i;
    uint8_t sample_count;
    uint8_t next_sample;
    int16_t history[ACCEL_I2C_AVERAGE_SAMPLES][3];
    int32_t sums[3];
} AccelI2c;

/**
 * 首次调用前上下文必须清零。重新调用时先让已识别器件休眠；失败则保留
 * 待休眠状态并返回 false。随后清空上下文并探测、配置及回读验证。
 * 仅写已识别器件。U2 ID=0x05，±2g、62.5 Hz，只开加速度计。
 * U1 配置 CTRL1=0x47（50 Hz、XYZ），CTRL4=0x88（BDU、高分辨率、±2g）。
 * allow_sc7a20_candidate 默认应传 false，只有实物确认兼容后才传 true。
 * 无器件、未知标识、通信或配置失败均返回 false；应用应继续其余功能。
 * 没有主动延时；每次 HAL 事务超时5 ms，但 HAL 总线锁可能等待其他用户。
 * true 表示配置成功，首个有效数据仍需由后续 read 获取。
 */
bool accel_i2c_init(AccelI2c* accel, bool allow_sc7a20_candidate);

/**
 * 对已识别的传感器写 U1 CTRL1=0 或 U2 CTRL7=0 并回读，停止采样（仍有供电，不是断电）。
 * 未识别器件不写寄存器；无活动上下文时幂等成功。失败可再次调用重试。
 * 无论通信是否成功，均禁止 read 继续使用旧上下文。
 */
bool accel_i2c_deinit(AccelI2c* accel);

/**
 * 检查 STATUS 的 XYZ 新数据位后连续读6字节，不轮询、不延时。
 * 未初始化、无新数据、通信失败或零重力向量时返回 false，sample 保持原值。
 * 失败不向滑动窗口插入数据；通信恢复后可继续读，必要时应用重新 init。
 * 调用频率应不高于应用所需速率；50 Hz 下8样本窗口覆盖约160 ms。
 */
bool accel_i2c_read(AccelI2c* accel, AccelI2cSample* sample);

/* A-B mode uses U2 directly even on a board with both chips fitted. */
bool accel_i2c_init_gyro(AccelI2c* accel);
bool accel_i2c_read_gyro(AccelI2c* accel, float dps[3]);
