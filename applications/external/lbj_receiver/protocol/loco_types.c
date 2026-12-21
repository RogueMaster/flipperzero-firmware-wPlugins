#include "loco_types.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    uint16_t code;
    const char* name;
} LbjLocoType;

/* Codes as used by CIR/LBJ equipment. Chinese type names are given by their
 * usual abbreviation: DF 东风, DFH 东方红, BJ 北京, SS 韶山, GK 工矿, JF 解放,
 * QJ 前进, JS 建设; named one-off types are in pinyin. Multiple unit codes (300 and up) are left out because the
 * published tables disagree about them. Sorted by code. */
static const LbjLocoType lbj_loco_types[] = {
    {1, "JF"},         {3, "QJ"},       {5, "JS"},        {6, "KD7"},      {55, "LanJian-C"},
    {81, "DF21"},      {101, "DF"},     {102, "DF2"},     {103, "DF3"},    {104, "DF4"},
    {105, "DF4(K)"},   {106, "DF4C"},   {107, "DF5"},     {108, "DF5(W)"}, {109, "DF6"},
    {110, "DF7"},      {111, "DF8"},    {112, "DF9"},     {113, "DF10"},   {114, "DFH1"},
    {115, "DFH2"},     {116, "DFH3"},   {117, "DFH5"},    {118, "BJ"},     {119, "BJ(W)"},
    {120, "ND2"},      {121, "ND3"},    {122, "ND4"},     {123, "ND5"},    {124, "NY5"},
    {125, "NY6"},      {126, "NY7"},    {127, "QY"},      {128, "DFH21"},  {129, "DF7B"},
    {130, "DF5S"},     {131, "DF7C"},   {132, "DF7S"},    {133, "GK1"},    {134, "GK1F"},
    {135, "DF4E"},     {136, "DF7D"},   {137, "GK1A"},    {138, "DF11"},   {139, "TianAn"},
    {140, "DF10F"},    {141, "DF4D"},   {142, "DF8B"},    {143, "DF12"},   {144, "DF7E"},
    {145, "NYJ1"},     {146, "NZJ1"},   {147, "NZJ2"},    {148, "DF4DJ"},  {149, "XSG"},
    {150, "ShenZhou"}, {151, "NJ2"},    {152, "DF7G"},    {153, "NDJ3"},   {157, "FXN3D"},
    {158, "DF11G"},    {160, "HXN3"},   {161, "HXN5"},    {162, "HXN3B"},  {163, "HXN5B"},
    {167, "FXN3B"},    {170, "FXN5C"},  {171, "FXN3-J"},  {201, "8G"},     {202, "8K"},
    {203, "6G"},       {204, "6K"},     {205, "SS1"},     {206, "SS3"},    {207, "SS4"},
    {208, "SS5"},      {209, "SS6"},    {210, "SS3B"},    {211, "SS7"},    {212, "SS8"},
    {213, "SS7B"},     {214, "SS7C"},   {215, "SS6B"},    {216, "SS9"},    {217, "SS7D"},
    {218, "DJ-Panda"}, {219, "DJ1"},    {220, "DJ2"},     {221, "DJF"},    {222, "LanJian"},
    {223, "XianFeng"}, {224, "SS7E"},   {225, "SS4G"},    {226, "SS3C"},   {228, "TianSuo"},
    {229, "DJ4"},      {230, "KTT"},    {231, "HXD1"},    {232, "HXD2"},   {233, "HXD3"},
    {234, "HXD1B"},    {235, "HXD2B"},  {236, "HXD3B"},   {237, "HXD1C"},  {238, "HXD2C"},
    {239, "HXD3C"},    {240, "HXD1D"},  {241, "HXD2D"},   {242, "HXD3D"},  {243, "FXD1B"},
    {244, "FXD2B"},    {245, "FXD1"},   {246, "FXD3"},    {247, "FXD1-J"}, {248, "FXD3-J"},
    {249, "KZ25TA"},   {251, "KZ25TB"}, {252, "HXD1D-J"}, {254, "FXD1H"},
};

const char* lbj_loco_type_name(uint16_t code) {
    size_t low = 0;
    size_t high = sizeof(lbj_loco_types) / sizeof(lbj_loco_types[0]);
    while(low < high) {
        size_t mid = (low + high) / 2;
        if(lbj_loco_types[mid].code == code) return lbj_loco_types[mid].name;
        if(lbj_loco_types[mid].code < code) {
            low = mid + 1;
        } else {
            high = mid;
        }
    }
    return NULL;
}

void lbj_loco_format(const char* loco, char* text, size_t size) {
    if(strlen(loco) != 8) {
        snprintf(text, size, "%s", loco);
        return;
    }

    uint16_t code = (uint16_t)((loco[0] - '0') * 100 + (loco[1] - '0') * 10 + (loco[2] - '0'));
    /* Road numbers are painted with four digits */
    const char* number = (loco[3] == '0') ? loco + 4 : loco + 3;

    const char* name = lbj_loco_type_name(code);
    if(name) {
        snprintf(text, size, "%s-%s", name, number);
    } else {
        snprintf(text, size, "#%.3s-%s", loco, number);
    }
}
