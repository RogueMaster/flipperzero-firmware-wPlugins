#include <datetime.h>
#include <stdbool.h>
#include <furi.h>

#include "suica_structs_i.h"

#define SUICA_RAILWAY_UNKNOWN_NAME "Unknown"

// The railway lines are in files/suica/AreaX/line_0xXX.txt, next to their stations.
// Each line starts with a LINE row, and the station rows below it belong to it:
//
//   LINE,line name,company,line code,x,y,Japanese line name
//   line id,station id,line name,station name,station number,station code,Japanese station name
//
// company is one of the names below. x and y nudge the line code or the logo on the
// page 2 badge. A line whose stations are not all together needs its LINE row again.
//
// The Japanese names are optional, a ride without them is shown in English. Up to 6
// characters of a line name and 10 of a station name fit. They can only use characters
// that are in files/suica/fonts.
//
// The station code is its letter code (TYO for Tokyo), or 0 without one.
// - JR Kyushu: used instead of the line code, because Kagoshima Main changes along the way
// - Osaka Metro: the badge shape, 0 for a rectangle and 1 for a circle
static const char* const suica_company_names[SuicaRailwayTypeMax] = {
    [SuicaKeikyu] = "Keikyu",
    [SuicaTokyoMetro] = "TokyoMetro",
    [SuicaToei] = "Toei",
    [SuicaJREast] = "JREast",
    [SuicaJRCentral] = "JRCentral",
    [SuicaJRWest] = "JRWest",
    [SuicaJRKyushu] = "JRKyushu",
    [SuicaJRHokkaido] = "JRHokkaido",
    [SuicaJRShikoku] = "JRShikoku",
    [SuicaJRPageOneOnly] = "JRPageOneOnly",
    [SuicaAoimoriPageOneOnly] = "AoimoriPageOneOnly",
    [SuicaShinanoPageOneOnly] = "ShinanoPageOneOnly",
    [SuicaETRPageOneOnly] = "ETRPageOneOnly",
    [SuicaTokyu] = "Tokyu",
    [SuicaMobile] = "Mobile",
    [SuicaTWR] = "TWR",
    [SuicaYurikamome] = "Yurikamome",
    [SuicaTokyoMonorail] = "TokyoMonorail",
    [SuicaOsakaMetro] = "OsakaMetro",
};

// The bus companies are in files/suica/Bus/company_0xXXXX.txt, one file per company code:
//
//   COMPANY,Japanese name,English name,logo
//   stop code,Japanese stop name,English stop name
//
// The stops have to be sorted by their code, the search depends on it.
//
// logo is one of the names above that has a picture below, or 0 for no flag.
static const Icon* const suica_flag_logos[SuicaRailwayTypeMax] = {
    [SuicaKeikyu] = &I_Suica_KeikyuLogo,
    [SuicaToei] = &I_Suica_ToeiLogo,
    [SuicaJREast] = &I_Suica_JRLogo,
    [SuicaTokyu] = &I_Suica_TokyuLogo,
};

// Line codes that are drawn as a picture on the page 2 badge
typedef struct {
    uint8_t company;
    char line_code[3];
    const Icon* icon;
} SuicaLineLogo;

static const SuicaLineLogo suica_line_logos[] = {
    {SuicaTWR, "R", &I_Suica_RinkaiR},
    {SuicaYurikamome, "U", &I_Suica_YurikamomeU},
    {SuicaKeikyu, "KK", &I_Suica_KeikyuKK},

    {SuicaTokyoMetro, "G", &I_Suica_GinzaG},
    {SuicaTokyoMetro, "C", &I_Suica_ChiyodaC},
    {SuicaTokyoMetro, "Y", &I_Suica_YurakuchoY},
    {SuicaTokyoMetro, "H", &I_Suica_HibiyaH},
    {SuicaTokyoMetro, "T", &I_Suica_TozaiT},
    {SuicaTokyoMetro, "M", &I_Suica_MarunouchiM},
    {SuicaTokyoMetro, "Mb", &I_Suica_MarunouchiHonanchoMb},
    {SuicaTokyoMetro, "Z", &I_Suica_HanzomonZ},
    {SuicaTokyoMetro, "N", &I_Suica_NambokuN},

    {SuicaJRHokkaido, "G", &I_Suica_GinzaG},
    {SuicaJRShikoku, "G", &I_Suica_GinzaG},

    {SuicaToei, "A", &I_Suica_AsakusaA},
    {SuicaToei, "I", &I_Suica_MitaI},
    {SuicaToei, "S", &I_Suica_ShinjukuS},
    {SuicaToei, "E", &I_Suica_OedoE},
};
