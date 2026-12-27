#include "sgp4.h"

#include <math.h>

#ifdef M_PI
#undef M_PI
#endif
#define M_PI ((double)3.14159265358979323846L)

static const double TWOPI = ((double)2.0L) * M_PI;
static const double DEG2RAD = M_PI / ((double)180.0L);
static const double RADIUS = ((double)6378.135L);
static const double MU = ((double)398600.8L);
static const double J2 = ((double)0.001082616L);
static const double J3 = -((double)0.00000253881L);
static const double J4 = -((double)0.00000165597L);

static double xke(void) {
    return ((double)60.0L) / sqrt(RADIUS * RADIUS * RADIUS / MU);
}

static double wrap_positive(double angle) {
    angle = fmod(angle, TWOPI);
    if(angle < ((double)0.0L)) angle += TWOPI;
    return angle;
}

double sgp4_gstime(double jdut1) {
    double tut1 = (jdut1 - ((double)2451545.0L)) / ((double)36525.0L);
    double temp = -((double)6.2e-6L) * tut1 * tut1 * tut1 + ((double)0.093104L) * tut1 * tut1 +
                  (((double)876600.0L) * ((double)3600.0L) + ((double)8640184.812866L)) * tut1 +
                  ((double)67310.54841L);
    temp = fmod(temp * DEG2RAD / ((double)240.0L), TWOPI);
    if(temp < ((double)0.0L)) temp += TWOPI;
    return temp;
}

bool sgp4_init(
    Sgp4Sat* sat,
    double epoch_unix,
    double bstar,
    double ecco,
    double argpo,
    double inclo,
    double mo,
    double no_kozai,
    double nodeo) {
    const double x2o3 = ((double)2.0L) / ((double)3.0L);
    const double temp4 = ((double)1.5e-12L);
    double ke = xke();
    double j3oj2 = J3 / J2;

    sat->error = 0;
    sat->bstar = bstar;
    sat->ecco = ecco;
    sat->argpo = argpo;
    sat->inclo = inclo;
    sat->mo = mo;
    sat->nodeo = nodeo;
    sat->epoch_unix = epoch_unix;

    double eccsq = ecco * ecco;
    double omeosq = ((double)1.0L) - eccsq;
    double rteosq = sqrt(omeosq);
    double cosio = cos(inclo);
    double cosio2 = cosio * cosio;

    double ak = pow(ke / no_kozai, x2o3);
    double d1 =
        ((double)0.75L) * J2 * (((double)3.0L) * cosio2 - ((double)1.0L)) / (rteosq * omeosq);
    double del = d1 / (ak * ak);
    double adel = ak * (((double)1.0L) - del * del -
                        del * (((double)1.0L) / ((double)3.0L) +
                               ((double)134.0L) * del * del / ((double)81.0L)));
    del = d1 / (adel * adel);
    double no = no_kozai / (((double)1.0L) + del);
    sat->no_unkozai = no;

    double ao = pow(ke / no, x2o3);
    double sinio = sin(inclo);
    double po = ao * omeosq;
    double con42 = ((double)1.0L) - ((double)5.0L) * cosio2;
    sat->con41 = -con42 - cosio2 - cosio2;
    double posq = po * po;
    double rp = ao * (((double)1.0L) - ecco);

    if(TWOPI / no >= ((double)225.0L)) {
        sat->error = 7;
        return false;
    }

    double ss = ((double)78.0L) / RADIUS + ((double)1.0L);
    double qzms2ttemp = (((double)120.0L) - ((double)78.0L)) / RADIUS;
    double qzms2t = qzms2ttemp * qzms2ttemp * qzms2ttemp * qzms2ttemp;

    sat->isimp = 0;
    if(rp < ((double)220.0L) / RADIUS + ((double)1.0L)) sat->isimp = 1;

    double sfour = ss;
    double qzms24 = qzms2t;
    double perige = (rp - ((double)1.0L)) * RADIUS;
    if(perige < ((double)156.0L)) {
        sfour = perige - ((double)78.0L);
        if(perige < ((double)98.0L)) sfour = ((double)20.0L);
        double qzms24temp = (((double)120.0L) - sfour) / RADIUS;
        qzms24 = qzms24temp * qzms24temp * qzms24temp * qzms24temp;
        sfour = sfour / RADIUS + ((double)1.0L);
    }

    double pinvsq = ((double)1.0L) / posq;
    double tsi = ((double)1.0L) / (ao - sfour);
    sat->eta = ao * ecco * tsi;
    double etasq = sat->eta * sat->eta;
    double eeta = ecco * sat->eta;
    double psisq = fabs(((double)1.0L) - etasq);
    double coef = qzms24 * pow(tsi, ((double)4.0L));
    double coef1 = coef / pow(psisq, ((double)3.5L));
    double cc2 =
        coef1 * no *
        (ao * (((double)1.0L) + ((double)1.5L) * etasq + eeta * (((double)4.0L) + etasq)) +
         ((double)0.375L) * J2 * tsi / psisq * sat->con41 *
             (((double)8.0L) + ((double)3.0L) * etasq * (((double)8.0L) + etasq)));
    sat->cc1 = bstar * cc2;
    double cc3 = ((double)0.0L);
    if(ecco > ((double)1.0e-4L)) {
        cc3 = -((double)2.0L) * coef * tsi * j3oj2 * no * sinio / ecco;
    }
    sat->x1mth2 = ((double)1.0L) - cosio2;
    sat->cc4 = ((double)2.0L) * no * coef1 * ao * omeosq *
               (sat->eta * (((double)2.0L) + ((double)0.5L) * etasq) +
                ecco * (((double)0.5L) + ((double)2.0L) * etasq) -
                J2 * tsi / (ao * psisq) *
                    (-((double)3.0L) * sat->con41 *
                         (((double)1.0L) - ((double)2.0L) * eeta +
                          etasq * (((double)1.5L) - ((double)0.5L) * eeta)) +
                     ((double)0.75L) * sat->x1mth2 *
                         (((double)2.0L) * etasq - eeta * (((double)1.0L) + etasq)) *
                         cos(((double)2.0L) * argpo)));
    sat->cc5 = ((double)2.0L) * coef1 * ao * omeosq *
               (((double)1.0L) + ((double)2.75L) * (etasq + eeta) + eeta * etasq);

    double cosio4 = cosio2 * cosio2;
    double temp1 = ((double)1.5L) * J2 * pinvsq * no;
    double temp2 = ((double)0.5L) * temp1 * J2 * pinvsq;
    double temp3 = -((double)0.46875L) * J4 * pinvsq * pinvsq * no;
    sat->mdot = no + ((double)0.5L) * temp1 * rteosq * sat->con41 +
                ((double)0.0625L) * temp2 * rteosq *
                    (((double)13.0L) - ((double)78.0L) * cosio2 + ((double)137.0L) * cosio4);
    sat->argpdot = -((double)0.5L) * temp1 * con42 +
                   ((double)0.0625L) * temp2 *
                       (((double)7.0L) - ((double)114.0L) * cosio2 + ((double)395.0L) * cosio4) +
                   temp3 * (((double)3.0L) - ((double)36.0L) * cosio2 + ((double)49.0L) * cosio4);
    double xhdot1 = -temp1 * cosio;
    sat->nodedot = xhdot1 + (((double)0.5L) * temp2 * (((double)4.0L) - ((double)19.0L) * cosio2) +
                             ((double)2.0L) * temp3 * (((double)3.0L) - ((double)7.0L) * cosio2)) *
                                cosio;
    sat->omgcof = bstar * cc3 * cos(argpo);
    sat->xmcof = ((double)0.0L);
    if(ecco > ((double)1.0e-4L)) sat->xmcof = -x2o3 * coef * bstar / eeta;
    sat->nodecf = ((double)3.5L) * omeosq * xhdot1 * sat->cc1;
    sat->t2cof = ((double)1.5L) * sat->cc1;
    if(fabs(cosio + ((double)1.0L)) > ((double)1.5e-12L)) {
        sat->xlcof = -((double)0.25L) * j3oj2 * sinio * (((double)3.0L) + ((double)5.0L) * cosio) /
                     (((double)1.0L) + cosio);
    } else {
        sat->xlcof =
            -((double)0.25L) * j3oj2 * sinio * (((double)3.0L) + ((double)5.0L) * cosio) / temp4;
    }
    sat->aycof = -((double)0.5L) * j3oj2 * sinio;
    double delmotemp = ((double)1.0L) + sat->eta * cos(mo);
    sat->delmo = delmotemp * delmotemp * delmotemp;
    sat->sinmao = sin(mo);
    sat->x7thm1 = ((double)7.0L) * cosio2 - ((double)1.0L);

    sat->d2 = ((double)0.0L);
    sat->d3 = ((double)0.0L);
    sat->d4 = ((double)0.0L);
    sat->t3cof = ((double)0.0L);
    sat->t4cof = ((double)0.0L);
    sat->t5cof = ((double)0.0L);
    if(sat->isimp != 1) {
        double cc1sq = sat->cc1 * sat->cc1;
        sat->d2 = ((double)4.0L) * ao * tsi * cc1sq;
        double temp = sat->d2 * tsi * sat->cc1 / ((double)3.0L);
        sat->d3 = (((double)17.0L) * ao + sfour) * temp;
        sat->d4 = ((double)0.5L) * temp * ao * tsi *
                  (((double)221.0L) * ao + ((double)31.0L) * sfour) * sat->cc1;
        sat->t3cof = sat->d2 + ((double)2.0L) * cc1sq;
        sat->t4cof =
            ((double)0.25L) * (((double)3.0L) * sat->d3 +
                               sat->cc1 * (((double)12.0L) * sat->d2 + ((double)10.0L) * cc1sq));
        sat->t5cof =
            ((double)0.2L) * (((double)3.0L) * sat->d4 + ((double)12.0L) * sat->cc1 * sat->d3 +
                              ((double)6.0L) * sat->d2 * sat->d2 +
                              ((double)15.0L) * cc1sq * (((double)2.0L) * sat->d2 + cc1sq));
    }

    double r[3];
    double v[3];
    return sgp4_propagate(sat, ((double)0.0L), r, v);
}

bool sgp4_propagate(Sgp4Sat* sat, double minutes, double r[3], double v[3]) {
    const double x2o3 = ((double)2.0L) / ((double)3.0L);
    double ke = xke();
    double vkmpersec = RADIUS * ke / ((double)60.0L);

    sat->error = 0;
    double t = minutes;
    double xmdf = sat->mo + sat->mdot * t;
    double argpdf = sat->argpo + sat->argpdot * t;
    double nodedf = sat->nodeo + sat->nodedot * t;
    double argpm = argpdf;
    double mm = xmdf;
    double t2 = t * t;
    double nodem = nodedf + sat->nodecf * t2;
    double tempa = ((double)1.0L) - sat->cc1 * t;
    double tempe = sat->bstar * sat->cc4 * t;
    double templ = sat->t2cof * t2;

    if(sat->isimp != 1) {
        double delomg = sat->omgcof * t;
        double delmtemp = ((double)1.0L) + sat->eta * cos(xmdf);
        double delm = sat->xmcof * (delmtemp * delmtemp * delmtemp - sat->delmo);
        double temp = delomg + delm;
        mm = xmdf + temp;
        argpm = argpdf - temp;
        double t3 = t2 * t;
        double t4 = t3 * t;
        tempa = tempa - sat->d2 * t2 - sat->d3 * t3 - sat->d4 * t4;
        tempe = tempe + sat->bstar * sat->cc5 * (sin(mm) - sat->sinmao);
        templ = templ + sat->t3cof * t3 + t4 * (sat->t4cof + t * sat->t5cof);
    }

    double nm = sat->no_unkozai;
    double em = sat->ecco;
    double inclm = sat->inclo;
    if(nm <= ((double)0.0L)) {
        sat->error = 2;
        return false;
    }

    double am = pow(ke / nm, x2o3) * tempa * tempa;
    nm = ke / pow(am, ((double)1.5L));
    em = em - tempe;
    if(em >= ((double)1.0L) || em < -((double)0.001L)) {
        sat->error = 1;
        return false;
    }
    if(em < ((double)1.0e-6L)) em = ((double)1.0e-6L);

    mm = mm + sat->no_unkozai * templ;
    double xlm = mm + argpm + nodem;

    nodem = wrap_positive(nodem);
    argpm = wrap_positive(argpm);
    xlm = wrap_positive(xlm);
    mm = wrap_positive(xlm - argpm - nodem);

    double axnl = em * cos(argpm);
    double temp = ((double)1.0L) / (am * (((double)1.0L) - em * em));
    double aynl = em * sin(argpm) + temp * sat->aycof;
    double xl = mm + argpm + nodem + temp * sat->xlcof * axnl;

    double u = wrap_positive(xl - nodem);
    double eo1 = u;
    double tem5 = ((double)9999.9L);
    int ktr = 1;
    double sineo1 = ((double)0.0L);
    double coseo1 = ((double)0.0L);
    while(fabs(tem5) >= ((double)1.0e-12L) && ktr <= 10) {
        sineo1 = sin(eo1);
        coseo1 = cos(eo1);
        tem5 = ((double)1.0L) - coseo1 * axnl - sineo1 * aynl;
        tem5 = (u - aynl * coseo1 + axnl * sineo1 - eo1) / tem5;
        if(fabs(tem5) >= ((double)0.95L))
            tem5 = tem5 > ((double)0.0L) ? ((double)0.95L) : -((double)0.95L);
        eo1 = eo1 + tem5;
        ktr++;
    }

    double ecose = axnl * coseo1 + aynl * sineo1;
    double esine = axnl * sineo1 - aynl * coseo1;
    double el2 = axnl * axnl + aynl * aynl;
    double pl = am * (((double)1.0L) - el2);
    if(pl < ((double)0.0L)) {
        sat->error = 4;
        return false;
    }

    double rl = am * (((double)1.0L) - ecose);
    double rdotl = sqrt(am) * esine / rl;
    double rvdotl = sqrt(pl) / rl;
    double betal = sqrt(((double)1.0L) - el2);
    temp = esine / (((double)1.0L) + betal);
    double sinu = am / rl * (sineo1 - aynl - axnl * temp);
    double cosu = am / rl * (coseo1 - axnl + aynl * temp);
    double su = atan2(sinu, cosu);
    double sin2u = (cosu + cosu) * sinu;
    double cos2u = ((double)1.0L) - ((double)2.0L) * sinu * sinu;
    temp = ((double)1.0L) / pl;
    double temp1 = ((double)0.5L) * J2 * temp;
    double temp2 = temp1 * temp;

    double mrt = rl * (((double)1.0L) - ((double)1.5L) * temp2 * betal * sat->con41) +
                 ((double)0.5L) * temp1 * sat->x1mth2 * cos2u;
    su = su - ((double)0.25L) * temp2 * sat->x7thm1 * sin2u;
    double xnode = nodem + ((double)1.5L) * temp2 * cos(inclm) * sin2u;
    double xinc = inclm + ((double)1.5L) * temp2 * cos(inclm) * sin(inclm) * cos2u;
    double mvt = rdotl - nm * temp1 * sat->x1mth2 * sin2u / ke;
    double rvdot = rvdotl + nm * temp1 * (sat->x1mth2 * cos2u + ((double)1.5L) * sat->con41) / ke;

    double sinsu = sin(su);
    double cossu = cos(su);
    double snod = sin(xnode);
    double cnod = cos(xnode);
    double sini = sin(xinc);
    double cosi = cos(xinc);
    double xmx = -snod * cosi;
    double xmy = cnod * cosi;
    double ux = xmx * sinsu + cnod * cossu;
    double uy = xmy * sinsu + snod * cossu;
    double uz = sini * sinsu;
    double vx = xmx * cossu - cnod * sinsu;
    double vy = xmy * cossu - snod * sinsu;
    double vz = sini * cossu;

    double mr = mrt * RADIUS;
    r[0] = mr * ux;
    r[1] = mr * uy;
    r[2] = mr * uz;
    v[0] = (mvt * ux + rvdot * vx) * vkmpersec;
    v[1] = (mvt * uy + rvdot * vy) * vkmpersec;
    v[2] = (mvt * uz + rvdot * vz) * vkmpersec;

    if(mrt < ((double)1.0L)) {
        sat->error = 6;
        return false;
    }
    return true;
}
