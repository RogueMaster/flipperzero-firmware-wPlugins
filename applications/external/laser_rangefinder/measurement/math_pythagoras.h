#pragma once

#include <stdbool.h>

/* 纯C单点投影；距离及高度均为毫米，角度为度，正 pitch 表示向上。
 * 假设测距轴已与姿态计算的前向轴对齐，且测量时设备基本静止。
 * 所有函数均拒绝非有限输入、负距离和超出[-90,90]的 pitch；
 * 输出指针为空或结果溢出时也返回 false，失败保持输出原值。
 */
typedef struct {
    float horizontal_mm; /* 水平距离，非负。 */
    float vertical_mm; /* 相对测距原点的带符号高度，向上为正。 */
} MathPythagorasProjection;

/** 单点投影：水平=d*cos(pitch)，垂直=d*sin(pitch)。 */
bool math_pythagoras_project(
    float distance_mm,
    float pitch_deg,
    MathPythagorasProjection* projection);

/**
 * 两次测量的高度差：第二目标高度减第一目标高度，向上为正。
 * 要求两次测量的测距原点具有相同高度；目标无需位于同一竖直线上。
 * 若设备原点高度发生变化，调用方必须另外补偿原点高度差。
 */
bool math_pythagoras_height_difference(
    float first_distance_mm,
    float first_pitch_deg,
    float second_distance_mm,
    float second_pitch_deg,
    float* height_difference_mm);

/**
 * 测距基准面偏移：修正斜距=原始斜距 distance_mm+baseline_offset_mm。
 * 例如后端基准位于激光原点之后100 mm，则偏移传 +100。
 * 调用方先修正斜距，再将修正结果交给 project 或 height_difference。
 * 此处偏移沿测距轴，不表示设备离地高度；正负偏移均可，
 * 原始及修正距离均须非负，所有输入及输出均须有限。
 */
bool math_pythagoras_apply_baseline(
    float distance_mm,
    float baseline_offset_mm,
    float* corrected_distance_mm);
