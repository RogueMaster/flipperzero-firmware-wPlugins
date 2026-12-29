#pragma once
// Radio fields only, from https://api.meshcore.nz/api/v1/config
static const struct {
    const char* name;
    RfValues rf;
} mc_presets[] = {
    {"AU", {915800, 250000, 10, 5}},
    {"AU (Narrow)", {916575, 62500, 7, 7}},
    {"AU (Mid)", {915075, 125000, 9, 5}},
    {"AU: SA, WA", {923125, 62500, 8, 8}},
    {"AU: QLD", {923125, 62500, 8, 5}},
    {"Brazil", {923125, 62500, 8, 8}},
    {"Canada", {910525, 62500, 7, 5}},
    {"Costa Rica", {910525, 125000, 11, 5}},
    {"EU/UK (Narrow)", {869618, 62500, 8, 8}},
    {"EU/UK legacy", {869525, 250000, 11, 5}},
    {"CZ (Narrow)", {869432, 62500, 7, 5}},
    {"EU 433 Long", {433650, 250000, 11, 5}},
    {"EU 433 Narrow", {433650, 62500, 8, 8}},
    {"Hungary", {869618, 62500, 7, 5}},
    {"Netherlands", {869618, 62500, 7, 5}},
    {"NL Limburg", {869618, 62500, 8, 8}},
    {"NZ (Narrow)", {917375, 62500, 7, 5}},
    {"NZ (Gisborne)", {917375, 250000, 11, 5}},
    {"Portugal 433", {433375, 62500, 9, 6}},
    {"Portugal 868", {869618, 62500, 7, 6}},
    {"Slovakia", {869618, 62500, 7, 5}},
    {"Switzerland", {869618, 62500, 8, 8}},
    {"Thailand", {921000, 62500, 7, 5}},
    {"USA", {910525, 62500, 7, 5}},
    {"USA SoCal", {927875, 62500, 7, 5}},
    {"Vietnam (Narrow)", {920250, 62500, 8, 5}},
    {"Vietnam legacy", {920250, 250000, 11, 5}},
};
