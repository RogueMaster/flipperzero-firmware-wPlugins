#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int error;
    int isimp;
    double bstar;
    double ecco;
    double argpo;
    double inclo;
    double mo;
    double nodeo;
    double no_unkozai;
    double mdot;
    double argpdot;
    double nodedot;
    double cc1;
    double cc4;
    double cc5;
    double d2;
    double d3;
    double d4;
    double delmo;
    double eta;
    double omgcof;
    double sinmao;
    double t2cof;
    double t3cof;
    double t4cof;
    double t5cof;
    double xlcof;
    double aycof;
    double xmcof;
    double nodecf;
    double con41;
    double x1mth2;
    double x7thm1;
    double epoch_unix;
} Sgp4Sat;

/* Initialize from already-parsed Keplerian elements.
 * Angles are radians. Mean motion is radians per minute.
 * Epoch is Unix seconds UTC. Returns false for deep-space orbits. */
bool sgp4_init(
    Sgp4Sat* sat,
    double epoch_unix,
    double bstar,
    double ecco,
    double argpo,
    double inclo,
    double mo,
    double no_kozai,
    double nodeo);

/* Propagate to minutes past epoch. Position km, velocity km/s, TEME. */
bool sgp4_propagate(Sgp4Sat* sat, double minutes, double r[3], double v[3]);

double sgp4_gstime(double jdut1);

#ifdef __cplusplus
}
#endif
