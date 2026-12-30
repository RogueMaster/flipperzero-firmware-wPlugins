#include "uscuid_ul.h"

#include <furi/furi.h>

bool uscuid_ul_data_is_writable(const UscuidUlData* data) {
    furi_assert(data);
    // Detection states are mutually exclusive (a UL-5 is found only when the USCUID probe failed).
    furi_assert(!(data->maybe_ul5 && data->is_uscuid_ul));

    // A confirmed USCUID-UL of a recognised, supported type (UL-C is display-only), or a
    // suspected UL-5 (cloned via the inverse UID write order; target type comes from the dump).
    return data->maybe_ul5 ||
           (data->is_uscuid_ul && data->type_known && (data->type != MfUltralightTypeMfulC));
}

const char* uscuid_ul_type_name(MfUltralightType type) {
    switch(type) {
    case MfUltralightTypeUL11:
        return "UL11";
    case MfUltralightTypeUL21:
        return "UL21";
    case MfUltralightTypeNTAG213:
        return "NTAG213";
    case MfUltralightTypeNTAG215:
        return "NTAG215";
    case MfUltralightTypeNTAG216:
        return "NTAG216";
    case MfUltralightTypeMfulC:
        return "UL-C";
    default:
        return "Unknown";
    }
}

const char* uscuid_ul_get_variant_name(const UscuidUlData* data) {
    furi_assert(data);
    furi_assert(!(data->maybe_ul5 && data->is_uscuid_ul));

    if(data->maybe_ul5) {
        return "UL-5 (probably)";
    }
    if(!data->is_uscuid_ul || !data->type_known) {
        return "Unknown";
    }
    if(data->type == MfUltralightTypeUL21 && data->is_ultra) {
        return "UL21 (Ultra)";
    }
    if(data->type == MfUltralightTypeMfulC) {
        return "UL-C (write N/A)";
    }
    return uscuid_ul_type_name(data->type);
}
