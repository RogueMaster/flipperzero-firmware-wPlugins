#ifndef RAVKAV_LISTS_H
#define RAVKAV_LISTS_H

#include <stdint.h>

static const struct {
    uint8_t issuer;
    const char* name;
} RAVKAV_ISSUERS_LIST[] = {
    {1, "Service Center (Postal Bank)"},
    {2, "Israel Railways"},
    {3, "Egged"},
    {4, "Egged Transport"},
    {5, "Dan"},
    {6, "NTT (United Bus Services)"},
    {7, "Nazareth Travel & Tourism"},
    {8, "GB Tours"},
    {9, "Omni Nazrin Express"},
    {10, "Eilot Regional Council"},
    {11, "Illit"},
    {14, "Nativ Express"},
    {15, "Metropoline"},
    {16, "Superbus"},
    {17, "Connex Veolia"},
    {18, "Kavim"},
    {19, "Metrodan"},
    {20, "Carmelit"},
    {21, "CityPass"},
    {22, "Tel Aviv Light Rail operator"},
    {23, "Galim (Narkis Gal)"},
    {24, "Golan Regional Council"},
    {25, "Afikim"},
    {30, "Dan North"},
    {31, "Dan South"},
    {32, "Dan Be'er Sheva"},
    {41, "East Jerusalem operators"},
    {42, "Jerusalem - Ramallah united"},
    {43, "Jerusalem - Mahane Shuafat"},
    {44, "Jerusalem - Anata united"},
    {45, "Jerusalem - Isawiya united"},
    {46, "Jabal Al Muhbar Ltd"},
    {47, "Jerusalem - Mount of Olives"},
    {48, "Abu-Tor Siluan bus company"},
    {49, "Isawiya - Mahane Shuafat united"},
    {50, "South Jerusalem united"},
    {51, "Jerusalem - Sur Baher united"},
    {52, "Ras-al Amud Izriya - Abu-Dis"},
    {53, "Jerusalem - A. Swahra united"},
    {98, "Tel Aviv Taxi Lines 2, 4 and 5"},
    {240, "Service Center (restores)"},
    {250, "Israel Defence Forces"},
};

#endif // RAVKAV_LISTS_H
