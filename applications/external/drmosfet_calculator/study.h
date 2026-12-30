#pragma once
#include "calc.h"
#include "lab.h"
typedef struct {
    const char *lhs, *num, *den;
} StudyEquation;
/* Authoring text is retained in source; the generated SD asset supplies it at runtime. */
#define STUDY_TEXT(legend_en, legend_pl, example_en, example_pl)
typedef struct {
    StudyEquation eq[7];
    unsigned n;
} StudyLesson;
typedef struct {
    const char* title[2];
    unsigned n;
    unsigned id[8];
} StudyGroup;
typedef enum {
    StudyScience,
    StudyLab,
    StudyProg,
    StudySmdR,
    StudySmdC,
    StudyAdvanced
} StudyKind;
typedef enum {
    CatScience,
    CatElectronics,
    CatPhysics,
    CatHeat,
    CatSmd
} StudyCategory;
static const StudyLesson study_lab[LAB_COUNT] = {
    {{{"U", "R*I", 0}},
     1 STUDY_TEXT(
         "U: voltage [V]\nR: resistance [ohm]\nI: current [A]",
         "U: napiecie [V]\nR: rezystancja [ohm]\nI: prad [A]",
         "1000 mA = 1 A.\nOhmic load.\nEx: 10 ohm, 0.2 A -> 2\nV.",
         "1000 mA = 1 A.\nOdbiornik omowy.\nNp. 10 ohm, 0.2 A -> 2\nV.")},
    {{{"I", "U", "R"}},
     1 STUDY_TEXT(
         "I: current [A]\nU: voltage [V]\nR: resistance [ohm]",
         "I: prad [A]\nU: napiecie [V]\nR: rezystancja [ohm]",
         "R must be > 0.\nOutput in mA.\nEx: 5 V/1000 ohm = 5\nmA.",
         "R musi byc > 0.\nWynik w mA.\nNp. 5 V/1000 ohm = 5\nmA.")},
    {{{"R", "U", "I"}},
     1 STUDY_TEXT(
         "R: resistance [ohm]\nU: voltage [V]\nI: current [A]",
         "R: rezystancja [ohm]\nU: napiecie [V]\nI: prad [A]",
         "I must be > 0.\nEx: 5 V/0.01 A = 500\nohm.",
         "I musi byc > 0.\nNp. 5 V/0.01 A = 500\nohm.")},
    {{{"P", "U*I", 0}},
     1 STUDY_TEXT(
         "P: power [W]\nU: voltage [V]\nI: current [A]",
         "P: moc [W]\nU: napiecie [V]\nI: prad [A]",
         "DC or resistive load.\nEx: 12 V*0.5 A = 6 W.",
         "DC lub obciazenie\nomowe.\nNp. 12 V*0.5 A = 6 W.")},
    {{{"Vout", "Vin*R2", "R1+R2"}},
     1 STUDY_TEXT(
         "Vin: input [V]\nVout: output [V]\nR1: upper [ohm]\nR2: lower [ohm]",
         "Vin: wejscie [V]\nVout: wyjscie [V]\nR1: gorny [ohm]\nR2: dolny [ohm]",
         "No output loading.\n12 V, 1k/2k -> 8 V.",
         "Bez obciazenia wyj.\n12 V, 1k/2k -> 8 V.")},
    {{{"R", "Us-Vf", "I"}},
     1 STUDY_TEXT(
         "R: series R [ohm]\nUs: supply [V]\nVf: LED drop [V]\nI: LED current [A]",
         "R: szeregowy [ohm]\nUs: zasilanie [V]\nVf: spadek LED [V]\nI: prad LED [A]",
         "Us > Vf, I > 0.\n5 V, 2 V, 15 mA -> 200\nohm.",
         "Us > Vf, I > 0.\n5 V, 2 V, 15 mA -> 200\nohm.")},
    {{{"P", "(Us-Vf)*I", 0}},
     1 STUDY_TEXT(
         "P: resistor loss [W]\nUs: supply [V]\nVf: LED drop [V]\nI: LED current [A]",
         "P: strata R [W]\nUs: zasilanie [V]\nVf: spadek LED [V]\nI: prad LED [A]",
         "Use rating margin.\n5 V, 2 V, 10 mA ->\n0.03 W.",
         "Dobierz zapas mocy.\n5 V, 2 V, 10 mA ->\n0.03 W.")},
    {{{"tau", "R*C", 0}},
     1 STUDY_TEXT(
         "tau: time [s]\nR: resistance [ohm]\nC: capacitance [F]",
         "tau: stala czasu [s]\nR: rezystancja [ohm]\nC: pojemnosc [F]",
         "63.2% charge at tau.\n1000 ohm, 100 uF ->\n100 ms.",
         "63.2% ladowania w tau.\n1000 ohm, 100 uF ->\n100 ms.")},
    {{{"f", "1", "2*pi*R*C"}},
     1 STUDY_TEXT(
         "f: cutoff [Hz]\npi: 3.14159\nR: resistance [ohm]\nC: capacitance [F]",
         "f: graniczna [Hz]\npi: 3.14159\nR: rezystancja [ohm]\nC: pojemnosc [F]",
         "First-order RC, -3 dB.\n1k, 1 uF -> 159 Hz.",
         "RC I rzedu, -3 dB.\n1k, 1 uF -> 159 Hz.")},
    {{{"R", "R1*R2", "R1+R2"}},
     1 STUDY_TEXT(
         "R: equivalent [ohm]\nR1,R2: resistors [ohm]",
         "R: zastepczy [ohm]\nR1,R2: rezystory [ohm]",
         "Same voltage across.\n100 and 100 -> 50 ohm.",
         "Wspolne napiecie.\n100 i 100 -> 50 ohm.")},
    {{{"R", "R1+R2", 0}},
     1 STUDY_TEXT(
         "R: equivalent [ohm]\nR1,R2: resistors [ohm]",
         "R: zastepczy [ohm]\nR1,R2: rezystory [ohm]",
         "Same current through.\n100+220 = 320 ohm.",
         "Ten sam prad.\n100+220 = 320 ohm.")},
    {{{"P", "U^2", "R"}},
     1 STUDY_TEXT(
         "P: power [W]\nU: voltage [V]\nR: resistance [ohm]",
         "P: moc [W]\nU: napiecie [V]\nR: rezystancja [ohm]",
         "Resistive load.\n10 V, 100 ohm -> 1 W.",
         "Obciazenie omowe.\n10 V, 100 ohm -> 1 W.")},
    {{{"P", "I^2*R", 0}},
     1 STUDY_TEXT(
         "P: power [W]\nI: current [A]\nR: resistance [ohm]",
         "P: moc [W]\nI: prad [A]\nR: rezystancja [ohm]",
         "Resistive load.\n100 mA, 100 ohm -> 1\nW.",
         "Obciazenie omowe.\n100 mA, 100 ohm -> 1\nW.")},
    {{{"R1", "R2*(Vin-Vout)", "Vout"}},
     1 STUDY_TEXT(
         "Vin,Vout: volts [V]\nR1: upper [ohm]\nR2: lower [ohm]",
         "Vin,Vout: napiecia [V]\nR1: gorny [ohm]\nR2: dolny [ohm]",
         "0<Vout<Vin; unloaded.\n10 V, 5 V, 1k -> 1k.",
         "0<Vout<Vin; bez obc.\n10 V, 5 V, 1k -> 1k.")},
    {{{"R2", "R1*Vout", "Vin-Vout"}},
     1 STUDY_TEXT(
         "Vin,Vout: volts [V]\nR1: upper [ohm]\nR2: lower [ohm]",
         "Vin,Vout: napiecia [V]\nR1: gorny [ohm]\nR2: dolny [ohm]",
         "0<Vout<Vin; unloaded.\n10 V, 5 V, 1k -> 1k.",
         "0<Vout<Vin; bez obc.\n10 V, 5 V, 1k -> 1k.")},
    {{{"C", "C1+C2", 0}},
     1 STUDY_TEXT(
         "C: equivalent [uF]\nC1,C2: caps [uF]",
         "C: zastepcza [uF]\nC1,C2: kond. [uF]",
         "Parallel; same\nvoltage.\n100+200 = 300 uF.",
         "Rownolegle, wspolne U.\n100+200 = 300 uF.")},
    {{{"C", "C1*C2", "C1+C2"}},
     1 STUDY_TEXT(
         "C: equivalent [uF]\nC1,C2: caps [uF]",
         "C: zastepcza [uF]\nC1,C2: kond. [uF]",
         "Series, ideal caps.\n100 and 100 -> 50 uF.",
         "Szeregowo, idealne.\n100 i 100 -> 50 uF.")},
    {{{"Xc", "1", "2*pi*f*C"}},
     1 STUDY_TEXT(
         "Xc: reactance [ohm]\nf: frequency [Hz]\nC: capacitance [F]\npi: 3.14159",
         "Xc: reaktancja [ohm]\nf: czest. [Hz]\nC: pojemnosc [F]\npi: 3.14159",
         "Sinusoidal AC.\n1 kHz,1 uF -> 159 ohm.",
         "AC sinusoidalne.\n1 kHz,1 uF -> 159 ohm.")},
    {{{"Xl", "2*pi*f*L", 0}},
     1 STUDY_TEXT(
         "Xl: reactance [ohm]\nf: frequency [Hz]\nL: inductance [H]\npi: 3.14159",
         "Xl: reaktancja [ohm]\nf: czest. [Hz]\nL: indukcyjnosc [H]\npi: 3.14159",
         "Ideal inductor AC.\n1 kHz,1 mH -> 6.28\nohm.",
         "Idealna cewka AC.\n1 kHz,1 mH -> 6.28\nohm.")},
    {{{"f", "1", "2*pi*sqrt(L*C)"}},
     1 STUDY_TEXT(
         "f: resonance [Hz]\nL: inductance [H]\nC: capacitance [F]\npi: 3.14159",
         "f: rezonans [Hz]\nL: indukcyjnosc [H]\nC: pojemnosc [F]\npi: 3.14159",
         "Ideal LC circuit.\n1 mH,1 uF -> 5.03 kHz.",
         "Idealny obwod LC.\n1 mH,1 uF -> 5.03 kHz.")},
    {{{"D", "100*tON", "T"}},
     1 STUDY_TEXT(
         "D: duty [%]\ntON: high time [ms]\nT: period [ms]",
         "D: wypelnienie [%]\ntON: czas stanu 1 [ms]\nT: okres [ms]",
         "0<=tON<=T.\n2 ms/10 ms -> 20%.",
         "0<=tON<=T.\n2 ms/10 ms -> 20%.")},
    {{{"Uavg", "Umax*D", "100"}},
     1 STUDY_TEXT(
         "Uavg: mean [V]\nUmax: high level [V]\nD: duty [%]",
         "Uavg: srednia [V]\nUmax: stan wysoki [V]\nD: wypelnienie [%]",
         "Low level assumed 0 V.\n5 V,20% -> 1 V.",
         "Stan niski 0 V.\n5 V,20% -> 1 V.")},
    {{{"f", "1", "T"}},
     1 STUDY_TEXT(
         "f: frequency [Hz]\nT: period [s]",
         "f: czestotliwosc [Hz]\nT: okres [s]",
         "1 ms = 0.001 s.\n1 ms -> 1000 Hz.",
         "1 ms = 0.001 s.\n1 ms -> 1000 Hz.")},
    {{{"E", "C*U^2", "2"}},
     1 STUDY_TEXT(
         "E: energy [J]\nC: capacitance [F]\nU: voltage [V]",
         "E: energia [J]\nC: pojemnosc [F]\nU: napiecie [V]",
         "Output in mJ.\n1000 uF,10 V -> 50 mJ.",
         "Wynik w mJ.\n1000 uF,10 V -> 50 mJ.")},
    {{{"t", "Q", "I"}},
     1 STUDY_TEXT(
         "t: ideal time [h]\nQ: capacity [mAh]\nI: current [mA]",
         "t: idealny czas [h]\nQ: pojemnosc [mAh]\nI: prad [mA]",
         "Constant draw; no\nlosses.\n2000/100 -> 20 h.",
         "Staly pobor, bez\nstrat.\n2000/100 -> 20 h.")},
    {{{"r", "Vout", "Vin"}, {"G", "20*log10(r)", 0}},
     2 STUDY_TEXT(
         "G: voltage gain [dB]\nVin,Vout: amplitudes\n[V]\nr: unitless ratio",
         "G: wzmocn. U [dB]\nVin,Vout: amplitudy\n[V]\n\nr: iloraz bez\njednostki",
         "Both >0; same units.\nSame impedance for\npower equivalence.\n1 V/10 V -> -20 dB.",
         "Oba >0; te same jedn.\nTa sama impedancja dla\nmocy.\n1 V/10 V -> -20 dB.")},
    {{{"r", "Pout", "Pin"}, {"G", "10*log10(r)", 0}},
     2 STUDY_TEXT(
         "G: power gain [dB]\nPin,Pout: power [W]\nr: unitless ratio",
         "G: wzmocn. P [dB]\nPin,Pout: moc [W]\nr: iloraz bez\njednostki",
         "Both > 0.\n100 W/1 W -> 20 dB.",
         "Oba > 0.\n100 W/1 W -> 20 dB.")},
    {{{"r", "L", "C"}, {"Rcrit", "2*sqrt(r)", 0}},
     2 STUDY_TEXT(
         "Rcrit: resistance\n[ohm]\nL: inductance [H]\nC: capacitance [F]\nr: L/C ratio [H/F]",
         "Rcrit: opor [ohm]\nL: indukcyjnosc [H]\nC: pojemnosc [F]\nr: iloraz [H/F]",
         "Series RLC critical\ndamping.\n1 mH,1000 uF -> 2 ohm.",
         "Szeregowy RLC,\ntlumienie krytyczne.\n1 mH,1000 uF -> 2 ohm.")},
    {{{"fR", "f0*c", "c-v"}, {"df", "fR-f0", 0}, {"c", "331.3+0.606*T", 0}},
     3 STUDY_TEXT(
         "f0: source [Hz]\nfR: received [Hz]\ndf: shift [Hz]\nc: sound speed [m/s]\nc=331.3+0.606*T\nT: air temp [C]\nv: source speed [m/s]",
         "f0: zrodlo [Hz]\nfR: odebrana [Hz]\ndf: zmiana [Hz]\nc: predk. dzw. [m/s]\nc=331.3+0.606*T\nT: temp. pow. [C]\nv: predk. zrodla [m/s]",
         "+ approach, - away.\nStationary observer,\nsubsonic.",
         "+ blizej, - dalej.\nNieruchomy sluchacz,\npoddzwiekowo.")},
    {{{"b", "v", "c"}, {"r", "1+b", "1-b"}, {"fR", "f0*sqrt(r)", 0}, {"df", "fR-f0", 0}},
     4 STUDY_TEXT(
         "f0,fR,df: freq [Hz]\nb,r: unitless\nv: radial speed [m/s]\nc: light speed [m/s]\nc=299792458",
         "f0,fR,df: czest. [Hz]\nb,r: bez jednostki\nv: predk. radialna\n[m/s]\nc: predk. sw. [m/s]\nc=299792458",
         "+ approach, - away.\nOne-way longitudinal.",
         "+ blizej, - dalej.\nFala w jedna strone.")},
    {{{"lambda", "c", "f"}},
     1 STUDY_TEXT(
         "lambda: length [m]\nc: light speed [m/s]\nc=299792458\nf: frequency [Hz]",
         "lambda: dlugosc [m]\nc: predk. sw. [m/s]\nc=299792458\nf: czestotliwosc [Hz]",
         "Vacuum/free space.\n300 MHz -> ~1 m.",
         "Proznia/powietrze.\n300 MHz -> ~1 m.")},
    {{{"L", "c", "4*f"}},
     1 STUDY_TEXT(
         "L: element length [m]\nc: light speed [m/s]\nf: frequency [Hz]",
         "L: dlugosc [m]\nc: predk. sw. [m/s]\nf: czestotliwosc [Hz]",
         "Ideal quarter wave;\nreal tuning differs.\n300 MHz -> ~0.25 m.",
         "Idealna cwierc fali;\nwymaga strojenia.\n300 MHz -> ~0.25 m.")},
    {{{"L", "c", "2*f"}},
     1 STUDY_TEXT(
         "L: total length [m]\nc: light speed [m/s]\nf: frequency [Hz]",
         "L: calk. dlugosc [m]\nc: predk. sw. [m/s]\nf: czestotliwosc [Hz]",
         "Ideal half wave; real\ntuning differs.\n300 MHz -> ~0.5 m.",
         "Idealna pol fali;\nwymaga strojenia.\n300 MHz -> ~0.5 m.")},
    {{{"c", "331.3+0.606*T", 0}},
     1 STUDY_TEXT(
         "c: speed [m/s]\nT: Celsius [C]",
         "c: predkosc [m/s]\nT: temperatura [C]",
         "Dry air, -50..60 C.\n20 C -> 343.42 m/s.",
         "Suche pow. -50..60 C.\n20 C -> 343.42 m/s.")},
    {{{"dT", "P*t", "4186*L"}},
     1 STUDY_TEXT(
         "dT: rise [C or K]\nP: delivered heat [W]\nt: time [s]\nL: water volume [L]\n4186 J/(kg K), 1kg/L.",
         "dT: wzrost [C lub K]\nP: moc ciepla [W]\nt: czas [s]\nL: woda [l]\n4186 J/(kg K), 1kg/l.",
         "Liquid, no losses or\nboiling.\n100 W,100 L,1 h ->\n0.86 C.",
         "Ciecz, bez strat i\nwrzenia.\n100 W,100 l,1 h ->\n0.86 C.")},
    {{{"t(min)", "4186*L*dT", "60*P"}},
     1 STUDY_TEXT(
         "t: time [min]\nL: water volume [L]\ndT: rise [C or K]\nP: heat power [W]\n4186 J/(kg K), 1kg/L.",
         "t: czas [min]\nL: objetosc wody [l]\ndT: wzrost [C lub K]\nP: moc ciepla [W]\n4186 J/(kg K), 1kg/l.",
         "No losses/boiling.\n1 L,80 C,2 kW -> 2.79\nmin.",
         "Bez strat i wrzenia.\n1 l,80 C,2 kW -> 2.79\nmin.")},
    {{{"P", "4186*L*dT", "t"}},
     1 STUDY_TEXT(
         "P: heat power [W]\nL: water volume [L]\ndT: rise [C or K]\nt: time [s]\n4186 J/(kg K), 1kg/L.",
         "P: moc ciepla [W]\nL: objetosc wody [l]\ndT: wzrost [C lub K]\nt: czas [s]\n4186 J/(kg K), 1kg/l.",
         "Ideal liquid water.\n1 L,1 C,60 s -> 69.8\nW.",
         "Idealna ciekla woda.\n1 l,1 C,60 s -> 69.8\nW.")},
    {{{"dT", "P*t", "1206*V"}},
     1 STUDY_TEXT(
         "dT: rise [C or K]\nP: heat power [W]\nt: time [s]\nV: air volume [m3]\n1206=1.2*1005\nJ/(m3*K).",
         "dT: wzrost [C lub K]\nP: moc grzania [W]\nt: czas [s]\nV: objetosc pow. [m3]\n1206=1.2*1005\nJ/(m3*K).",
         "Air only, no losses.\n1 kW,30m3,1min -> 1.66\nC.",
         "Tylko pow., bez strat.\n1 kW,30m3,1min -> 1.66\nC.")},
    {{{"t(min)", "1206*V*dT", "60*P"}},
     1 STUDY_TEXT(
         "t: time [min]\nV: air volume [m3]\ndT: rise [C or K]\nP: heat power [W]\n1206 J/(m3 K).",
         "t: czas [min]\nV: objetosc pow. [m3]\ndT: wzrost [C lub K]\nP: moc grzania [W]\n1206 J/(m3 K).",
         "Air only; no walls.\n1 kW,30m3,10 C -> 6.03\nmin.",
         "Tylko pow., bez scian.\n1 kW,30m3,10 C -> 6.03\nmin.")},
    {{{"P", "H*dT", 0}},
     1 STUDY_TEXT(
         "P: heat loss [W]\nH: total loss [W/K]\ndT: indoor-outdoor [K]",
         "P: straty ciepla [W]\nH: wsp. strat [W/K]\ndT: wew-zewn [K]",
         "Steady state; H\nincludes fabric and\nventilation.\n100 W/K,20 K -> 2 kW.",
         "Stan ustalony; H laczy\nprzenikanie i\nwentylacje.\n100 W/K,20 K -> 2 kW.")},
    {{{"E(Wh)", "P*t", "3600"}},
     1 STUDY_TEXT(
         "E: energy [Wh]\nP: power [W]\nt: time [s]",
         "E: energia [Wh]\nP: moc [W]\nt: czas [s]",
         "Constant power.\n1500 W,10 min -> 250\nWh.",
         "Stala moc.\n1500 W,10 min -> 250\nWh.")},
    {{{"P", "80*A", 0}},
     1 STUDY_TEXT(
         "P: example load [W]\nA: floor area [m2]",
         "P: przykl. moc [W]\nA: pow. podlogi [m2]",
         "80 W/m2: example only,\nnot sizing guidance.\n25 m2 -> 2000 W.",
         "80 W/m2: tylko\nprzyklad, nie dobor\ngrzejnika.\n25 m2 -> 2000 W.")},
    {{{"P", "A*q", 0}},
     1 STUDY_TEXT(
         "P: estimated load [W]\nA: floor area [m2]\nq: specific load\n[W/m2]",
         "P: szac. moc [W]\nA: pow. podlogi [m2]\nq: wskaznik [W/m2]",
         "Use measured/design q;\nrough estimate.\n25 m2,60 W/m2 -> 1500\nW.",
         "Uzyj q z\nprojektu/pomiaru;\nszacunek.\n\n25 m2,60 W/m2 -> 1500\nW.")},
    {{{"P", "U*A*dT", 0}},
     1 STUDY_TEXT(
         "P: surface loss [W]\nU: transmittance\n[W/(m2*K)]\nA: surface area [m2]\ndT: temp diff [K]",
         "P: straty przez sciane\n[W]\nU: przenikanie\n[W/(m2*K)]\nA: powierzchnia [m2]\ndT: roznica temp. [K]",
         "Steady conduction\nonly.\n0.25,100m2,20K -> 500\nW.",
         "Stan ustalony, bez\nwentylacji.\n0.25,100m2,20K -> 500\nW.")},
    {{{"dT", "Pnet*t", "3600*C"}},
     1 STUDY_TEXT(
         "dT: rise [C or K]\nPnet: power minus\nlosses [W]\nt: seconds [s]\nC: effective heat\ncapacity [Wh/K]",
         "dT: wzrost [C lub K]\nPnet: moc minus straty\n[W]\nt: czas [s]\nC: poj. cieplna [Wh/K]",
         "Constant net power and\nC.\n1kW,1kWh/K,1h -> 1 C.",
         "Stala moc netto i C.\n1kW,1kWh/K,1h -> 1 C.")},
    {{{"beta", "v", "c"}, {"gamma", "1", "@1-beta"}},
     2 STUDY_TEXT(
         "v: speed [m/s]\nc: 299792458 m/s\nbeta=v/c, 0<=beta<1\ngamma: Lorentz factor\nNo unit.",
         "v: predkosc [m/s]\nc: 299792458 m/s\nbeta=v/c, 0<=beta<1\ngamma: Lorentz\nBez jednostki.",
         "Inertial frames,\nconstant speed.\n0.8c: gamma=5/3.\nv=0: gamma=1.",
         "Uklady inercjalne,\nstala predkosc.\n0.8c: gamma=5/3.\nv=0: gamma=1.")},
    {{{"dt", "dt0", "@1-beta"}, {"dt", "gamma*dt0", 0}, {"beta", "v", "c"}},
     3 STUDY_TEXT(
         "dt0: proper time\ndt: observer time\ns/min/h: same unit\nv: speed, c: light\nbeta=v/c; gamma>=1",
         "dt0: czas wlasny\ndt: czas obserwatora\ns/min/h: ta sama jedn.\nv: predkosc, c: swiatlo\nbeta=v/c; gamma>=1",
         "At constant 0.8c:\n1 h proper -> 100 min\nobserver (1.6667 h).\nNo acceleration model.",
         "Przy stalym 0.8c:\n1 h wlasny -> 100 min\nobserw. (1.6667 h).\nBez modelu przysp.")},
    {{{"dt0", "dt", "gamma"}, {"gamma", "1", "@1-beta"}, {"beta", "v", "c"}},
     3 STUDY_TEXT(
         "dt0: proper time\ndt: observer time\ns/min/h: same unit\nv: speed, c: light\nbeta=v/c; gamma>=1",
         "dt0: czas wlasny\ndt: czas obserwatora\ns/min/h: ta sama jedn.\nv: predkosc, c: swiatlo\nbeta=v/c; gamma>=1",
         "At constant 0.8c:\n100 min observer ->\n60 min proper.\nInertial frames.",
         "Przy stalym 0.8c:\n100 min obserw. ->\n60 min wlasny.\nUklady inercjalne.")},
    {{{"L", "L0", "gamma"}, {"gamma", "1", "@1-beta"}, {"beta", "v", "c"}},
     3 STUDY_TEXT(
         "L0: rest length [m]\nL: observer length [m]\nAlong motion only.\nbeta=v/c; gamma>=1\nSimultaneous endpoints.",
         "L0: spocz. dlug. [m]\nL: dlugosc obs. [m]\nWzdluz ruchu.\nbeta=v/c; gamma>=1\nJednoczesny pomiar.",
         "At constant 0.8c:\n10 m rest -> 6 m\nobserved along motion.\nNo force/deformation.",
         "Przy stalym 0.8c:\n10 m w spocz. -> 6 m\nwzdluz ruchu.\nBez odksztalcenia.")},
    {{{"Ek", "@(gamma-1)*m*c", 0}, {"gamma", "1", "@1-beta"}, {"beta", "v", "c"}},
     3 STUDY_TEXT(
         "Ek: kinetic energy [J]\nm: rest mass [kg]>0\nc: 299792458 m/s\nbeta=v/c; gamma>=1\n0<=beta<1",
         "Ek: energia kin. [J]\nm: masa spocz. [kg]>0\nc: 299792458 m/s\nbeta=v/c; gamma>=1\n0<=beta<1",
         "1 kg at constant 0.8c:\nEk=5.99170119e16 J.\nSmall beta: avoids\nsubtraction error.\nMassive body only.",
         "1 kg przy stalym 0.8c:\nEk=5.99170119e16 J.\nMala beta: bez bledu\nodejmowania.\nTylko cialo masywne.")},
};
static const StudyLesson study_science[SciCount] = {
    {{{"0", "a*x^2+b*x+c", 0}, {"D", "b^2-4*a*c", 0}, {"x", "-b +/- sqrt(D)", "2*a"}},
     3 STUDY_TEXT(
         "a,b,c: coefficients\nx: unknown (root)\nD: discriminant",
         "a,b,c: wspolczynniki\nx: niewiadoma (pierw.)\nD: delta (wyroznik)",
         "a != 0; D<0 no real\nroots.\nD=0 one double root.\nD>0 two real roots.\nEx: 1,-5,6 -> 2,3.",
         "a != 0; D<0 brak\nrzeczyw.\nD=0 pierw. podwojny.\nD>0 dwa rzeczywiste.\nNp. 1,-5,6 -> 2,3.")},
    {{{"0", "x^3+p*x+q", 0},
      {"u", "q", "2"},
      {"v", "p", "3"},
      {"D", "u^2+v^3", 0},
      {"A", "-u+sqrt(D)", 0},
      {"B", "-u-sqrt(D)", 0},
      {"x", "cbrt(A)+cbrt(B)", 0}},
     7 STUDY_TEXT(
         "p,q: coefficients\nD: Cardano delta\nA,B: intermediate\nx: real root when D>0.\nD=0 repeated roots;\nD<0 three real roots.\nu=q/2, v=p/3\nu,v: intermediate",
         "p,q: wspolczynniki\nD: delta Cardana\nA,B: wielkosci pomocn.\nx: pierw. dla D>0.\nD=0 powtorzony, D<0\ntrzy rzeczyw. pierw.\nu=q/2, v=p/3\nu,v: pomocnicze",
         "Ex: p=24,q=-56 -> x=2.",
         "Np. p=24,q=-56 -> x=2.")},
    {{{"LCM", "a*b", "GCD(a,b)"}},
     1 STUDY_TEXT(
         "a,b: denominators\nGCD: greatest common\ndivisor\n\nLCM: least common\nmultiple",
         "a,b: mianowniki\nNWD: najwiekszy\nwspolny dzielnik\n\nNWW: najmniejsza\nwspolna wielokrotnosc",
         "Use positive integers.\n6 and 8 -> 24; factors\n4 and 3.",
         "Dodatnie calkowite.\n6 i 8 -> 24; razy 4 i\n3.")},
    {{{"n!", "1*2*...*n", 0}},
     1 STUDY_TEXT(
         "n: integer 0..69\n! means factorial.",
         "n: calkowita 0..69\n!: silnia.",
         "0!=1.\nCounting permutations.\n5!=120.",
         "0!=1.\nLiczba permutacji.\n5!=120.")},
    {{{"z", "x^y", 0}},
     1 STUDY_TEXT(
         "x: base\ny: exponent\nz: result",
         "x: podstawa\ny: wykladnik\nz: wynik",
         "For integer y,\nrepeated\nmultiplication;\nnegative x requires\ninteger exponent.\n2^8=256.",
         "Dla calk. y mnozenie\nwielokrotne; ujemna\npodstawa z calk. wykl.\n2^8=256.")},
    {{{"y", "sqrt(x)", 0}, {"x", "y*y", 0}},
     2 STUDY_TEXT(
         "x: radicand >=0\ny: nonnegative root",
         "x: podpierw. >=0\ny: nieujemny pierw.",
         "Inverse of squaring.\n144 -> 12.",
         "Odwrotnosc kwadratu.\n144 -> 12.")},
    {{{"y", "cbrt(x)", 0}, {"x", "y^3", 0}},
     2 STUDY_TEXT(
         "x: any real number\ny: cube root",
         "x: liczba rzeczywista\ny: pierw. 3 stopnia",
         "Signed roots allowed.\n-8 -> -2; 27 -> 3.",
         "Ujemne dozwolone.\n-8 -> -2; 27 -> 3.")},
    {{{"sin(a)", "p", "h"}},
     1 STUDY_TEXT(
         "a: angle [deg]\np: opposite side\nh: hypotenuse",
         "a: kat [stopnie]\np: bok naprzeciw a\nh: przeciwprostokatna",
         "Use same length units.\nRatio unitless. Right\ntriangle.\nsin(30)=0.5.",
         "Boki w tych samych\njedn.; iloraz bez\njedn.\nTrojkat prostokatny.\nsin(30)=0.5.")},
    {{{"cos(a)", "b", "h"}},
     1 STUDY_TEXT(
         "a: angle [deg]\nb: adjacent side\nh: hypotenuse",
         "a: kat [stopnie]\nb: bok przylegly do a\nh: przeciwprostokatna",
         "Use same length units.\nRatio unitless. Right\ntriangle.\ncos(60)=0.5.",
         "Boki w tych samych\njedn.; iloraz bez\njedn.\nTrojkat prostokatny.\ncos(60)=0.5.")},
    {{{"tan(a)", "sin(a)", "cos(a)"}},
     1 STUDY_TEXT(
         "a: angle [deg]",
         "a: kat [stopnie]",
         "Ratio unitless; cos(a)\ncannot be 0.\ntan(45)=1.",
         "Iloraz bez jednostki;\ncos(a) != 0.\ntan(45)=1.")},
    {{{"y", "ln(x)", 0}, {"x", "e^y", 0}},
     2 STUDY_TEXT(
         "x: positive number\ny: natural logarithm\ne: 2.71828...",
         "x: dodatnia liczba\ny: log. naturalny\ne: 2.71828...",
         "ln(e)=1.",
         "ln(e)=1.")},
    {{{"y", "log10(x)", 0}, {"x", "10^y", 0}},
     2 STUDY_TEXT(
         "x: positive number\ny: exponent base 10",
         "x: dodatnia liczba\ny: wykladnik podstawy\n10",
         "log10(1000)=3.",
         "log10(1000)=3.")},
    {{{"y", "abs(x)", 0}},
     1 STUDY_TEXT(
         "x: input\ny: nonnegative\nmagnitude",
         "x: liczba\ny: nieujemna wartosc",
         "Distance from zero.\nabs(-5)=5.",
         "Odleglosc od zera.\nabs(-5)=5.")},
    {{{"y", "x", "100"}},
     1 STUDY_TEXT(
         "x: percent [%]\ny: fraction, unitless",
         "x: procent [%]\ny: ulamek, bez jedn.",
         "Use to multiply a\nbase.\n25% -> 0.25.",
         "Pomnoz przez wartosc\nbazowa.\n25% -> 0.25.")},
    {{{"y", "1", "x"}},
     1 STUDY_TEXT(
         "x: nonzero number\ny: reciprocal",
         "x: liczba niezerowa\ny: odwrotnosc",
         "Inverse of multiply.\n1/4=0.25.",
         "Przeciwne do mnozenia.\n1/4=0.25.")},
    {{{"pi", "3.14159265...", 0}, {"O", "2*pi*r", 0}},
     2 STUDY_TEXT(
         "pi:\ncircumference/diameter\n, unitless\nO: circumference\nr: radius",
         "pi: obwod/srednica,\nbez jednostki\nO: obwod kola\nr: promien",
         "Use for circle\ncircumference in the\nsame length units.\npi=3.14159265...",
         "Do obwodu kola w tej\nsamej jednostce\ndlugosci.\npi=3.14159265...")},
    {{{"e", "2.71828183...", 0}},
     1 STUDY_TEXT(
         "Base of natural\nlogarithm, unitless.",
         "Podstawa log.\nnaturalnego, bez\njednostki.",
         "Exponential change.\nln(e)=1.",
         "Zmiana wykladnicza.\nln(e)=1.")},
    {{{"f(x)", "a*x^2+b*x+c", 0}, {"D", "b^2-4*a*c", 0}},
     2 STUDY_TEXT(
         "a,b,c: coefficients\nD: discriminant\na != 0",
         "a,b,c: wspolczynniki\nD: delta (wyroznik)\na != 0",
         "D>0: 2 real roots.\nD=0: 1 double root.\nD<0: no real roots.\n1,-5,6: D=25-24=1.",
         "D>0: 2 miejsca zer.\nD=0: 1 podwojne.\nD<0: brak rzeczyw.\n1,-5,6: D=25-24=1.")},
    {{{"p", "-b", "2*a"}, {"q", "-D", "4*a"}, {"D", "b^2-4*a*c", 0}},
     3 STUDY_TEXT(
         "a,b,c: coefficients\np: vertex x\nq: vertex y\nD: discriminant\na != 0",
         "a,b,c: wspolczynniki\np: x wierzcholka\nq: y wierzcholka\nD: delta\na != 0",
         "a>0: minimum.\na<0: maximum.\n1,-4,3: D=4;\np=2, q=-1.",
         "a>0: minimum.\na<0: maksimum.\n1,-4,3: D=4;\np=2, q=-1.")},
    {{{"x", "-b", "2*a"}},
     1 STUDY_TEXT(
         "a,b: coefficients\nx: symmetry line\na != 0",
         "a,b: wspolczynniki\nx: os symetrii\na != 0",
         "Vertical line through\nvertex x.\n1,-4: x=2.",
         "Pionowa prosta przez\nwierzcholek.\n1,-4: x=2.")},
    {{{"f(x)", "a*x^2+b*x+c", 0}},
     1 STUDY_TEXT(
         "a,b,c: coefficients\nx: chosen argument\nf(x): function value\na != 0",
         "a,b,c: wspolczynniki\nx: argument\nf(x): wartosc funkcji\na != 0",
         "Choose any real x.\n1,-4,3; x=2.\nf(2)=4-8+3=-1.",
         "Wybierz rzeczywiste x.\n1,-4,3; x=2.\nf(2)=4-8+3=-1.")},
    {{{"n!", "1*2*...*n", 0}},
     1 STUDY_TEXT(
         "n: integer, 0..200\n!: factorial\nExact integer result.\n0!=1.",
         "n: calkowita 0..200\n!: silnia\nWynik dokladny.\n0!=1.",
         "52 cards, all orders.\n52! has 68 digits.\n20!=2432902008176640000.\nScroll exact digits.",
         "52 karty, kolejnosci.\n52! ma 68 cyfr.\n20!=2432902008176640000.\nPrzewijaj cyfry.")},
    {{{"P(n,k)", "n!", "(n-k)!"}},
     1 STUDY_TEXT(
         "n: total, 0..200\nk: chosen, 0<=k<=n\nOrder matters.\nNo repetitions.",
         "n: calosc, 0..200\nk: wybrane, 0<=k<=n\nKolejnosc istotna.\nBez powtorzen.",
         "5 ordered cards from 52.\nP(52,5)=311875200.\nP(n,0)=1.",
         "5 kart z 52 po kolei.\nP(52,5)=311875200.\nP(n,0)=1.")},
    {{{"C(n,k)", "n!", "k!*(n-k)!"}},
     1 STUDY_TEXT(
         "n: total, 0..200\nk: chosen, 0<=k<=n\nOrder does not matter.\nNo repetitions.",
         "n: calosc, 0..200\nk: wybrane, 0<=k<=n\nKolejnosc niewazna.\nBez powtorzen.",
         "5-card hands from 52.\nC(52,5)=2598960.\nC(n,0)=1.",
         "5 kart z talii 52.\nC(52,5)=2598960.\nC(n,0)=1.")},
};
static const StudyLesson study_generic[4] = {
    {{{"N", "sum(digit*base^pos)", 0}},
     1 STUDY_TEXT(
         "N: number, unsigned\n64-bit\nbase: 2,10,16\n\npos: position from\nright\nDEC: digits 0..9\nBIN: digits 0..1\nHEX: digits 0..9,A..F",
         "N: liczba bez znaku\n64-bit\nbase: podstawa 2,10,16\npos: pozycja od prawej\nDEC: 0..9\nBIN: 0..1\nHEX: 0..9,A..F",
         "Convert numbers\nbetween bases. 255 DEC\n= FF HEX = 11111111\nBIN.",
         "Konwertuj miedzy\npodstawami. 255 DEC =\nFF HEX = 11111111 BIN.")},
    {{{"R", "N*10^m", 0}},
     1 STUDY_TEXT(
         "R: resistance [ohm]\nN: first 2/3 digits\nm: last digit,\nexponent\nR inside code: decimal\npoint",
         "R: opor [ohm]\nN: pierwsze 2/3 cyfry\nm: ostatnia, potega\nR w kodzie: przecinek",
         "472=47*10^2=4.7k ohm.\n1001=1k ohm. 4R7=4.7\nohm. 3/4 digit codes.",
         "472=47*10^2=4.7k ohm.\n1001=1k ohm. 4R7=4.7\nohm. Kody 3/4 cyfr.")},
    {{{"C", "N*10^m", 0}},
     1 STUDY_TEXT(
         "C: capacitance [pF]\nN: first 2 digits\nm: last digit,\nexponent\n1000 pF=1 nF\n1000 nF=1 uF",
         "C: pojemnosc [pF]\nN: pierwsze 2 cyfry\nm: ostatnia, potega\n1000 pF=1 nF\n1000 nF=1 uF",
         "104=100000 pF=100 nF.\nThree numeric digits\nonly.",
         "104=100000 pF=100 nF.\nTylko 3 cyfry.")},
    {{{"", "(2+3)*4 = 20", 0}, {"x", "sqrt(9)", 0}},
     2 STUDY_TEXT(
         "^: power; sqrt: root\ncbrt: cube root\n!: factorial\nln/log: logarithms\nsin/cos/tan: degrees\nAns: last result",
         "^: potega; sqrt:\npierw.\ncbrt: pierw. 3 stopnia\n!: silnia\nln/log: logarytmy\nsin/cos/tan: stopnie\nAns: ostatni wynik",
         "Expression calculator\n+ - * /: arithmetic\n^: power; x^2: square\n\nsqrt(x), cbrt(x):\nroots\n!: factorial; %: /100\nsin/cos/tan: degrees\nln/log: natural/base10\nAns: last result\n( ) override\nprecedence.\nD(a,b,c), X1/X2:\nquadratic.",
         "Kalkulator wyrazen\n+ - * /: dzialania\n^: potega; x^2:\nkwadrat\nsqrt(x), cbrt(x):\npierw.\n!: silnia; %: /100\nsin/cos/tan: stopnie\nln/log:\nnaturalny/dzies.\nAns: ostatni wynik\n( ) zmienia kolejnosc.\nD(a,b,c), X1/X2: rown.\nkwadr.")},
};
static const StudyGroup groups_science[] = {
    {{"Quadratic function", "Funkcja kwadratowa"},
     5,
     {SciQuadraticDelta, SciQuadratic, SciQuadraticVertex, SciQuadraticAxis, SciQuadraticValue}},
    {{"Cubic equation", "Rownanie szescienne"}, 1, {SciCardano}},
    {{"Huge numbers", "Ogromne liczby"}, 3, {SciExactFactorial, SciPermutations, SciCombinations}},
    {{"Fractions & factorial", "Ulamki, silnia"}, 2, {2, 3}},
    {{"Powers & roots", "Potegi, pierwiastki"}, 6, {4, 5, 6, 12, 13, 14}},
    {{"Trigonometry", "Trygonometria"}, 3, {7, 8, 9}},
    {{"Logs & constants", "Log i stale"}, 4, {10, 11, 15, 16}},
    {{"Expressions", "Wyrazenia"}, 1, {SciCount}},
};
static const StudyGroup groups_electronics[] = {
    {{"Ohm & power", "Ohm i moc"}, 6, {0, 1, 2, 3, 11, 12}},
    {{"LED & dividers", "LED i dzielniki"}, 5, {4, 5, 6, 13, 14}},
    {{"Series & parallel", "R i C: polaczenia"}, 4, {9, 10, 15, 16}},
    {{"RC, LC, reactance", "RC, LC, reaktancja"}, 7, {7, 8, 17, 18, 19, 23, 27}},
    {{"PWM & frequency", "PWM i czestotliwosc"}, 3, {20, 21, 22}},
    {{"Battery & gain", "Bateria i dB"}, 3, {24, 25, 26}},
};
static const StudyGroup groups_physics[] = {
    {{"Doppler", "Doppler"}, 2, {28, 29}},
    {{"Waves & antennas", "Fale i anteny"}, 3, {30, 31, 32}},
    {{"Sound speed", "Dzwiek"}, 1, {33}},
    {{"Relativity", "Teoria wzglednosci"}, 5, {45, 46, 47, 48, 49}},
};
static const StudyGroup groups_heat[] = {
    {{"Water & kettle", "Woda i czajnik"}, 3, {34, 35, 36}},
    {{"Room air", "Pokoj"}, 2, {37, 38}},
    {{"Building", "Budynek"}, 5, {39, 41, 42, 43, 44}},
    {{"Energy", "Energia"}, 1, {40}},
};
static const StudyGroup groups_smd[] = {
    {{"SMD decoder", "Kody SMD"}, 2, {0, 1}},
};
