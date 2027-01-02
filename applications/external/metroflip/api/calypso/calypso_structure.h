#pragma once

#include "calypso_i.h"

/* The records of a Calypso card are strings of bits, cut into fields as described by EN 1545 and
 * its national flavours (Intercode for France). The tables in cards/ list the fields of a record
 * in the order they have on the card, a group being followed by its members:
 *
 *   FINAL(key, n)      a value of n bits
 *   CONTAINER(key, n)  the n next items, one after the other
 *   BITMAP(key, n)     n bits that tell which of the n next items are there, the last bit being
 *                      for the first item, then these items
 *   REPEATER(key, n)   an n-bit count, then the next item that many times
 *
 * To decode one more field, look its key up with calypso_get(). To support one more card, describe
 * its records in a new table and add the missing keys to CalypsoKey.
 *
 * Only for the Calypso plugin: the macro names are too common to be visible everywhere. */

#define FINAL(key, size)     {CalypsoKey##key, CalypsoNodeFinal, size}
#define CONTAINER(key, size) {CalypsoKey##key, CalypsoNodeContainer, size}
#define BITMAP(key, size)    {CalypsoKey##key, CalypsoNodeBitmap, size}
#define REPEATER(key, size)  {CalypsoKey##key, CalypsoNodeRepeater, size}

typedef enum {
    CalypsoNodeFinal,
    CalypsoNodeContainer,
    CalypsoNodeBitmap,
    CalypsoNodeRepeater,
} CalypsoNodeType;

typedef struct {
    uint8_t key; // CalypsoKey
    uint8_t type; // CalypsoNodeType
    uint8_t size;
} CalypsoNode;

/* A record, as read from the card, and the table that describes it */
typedef struct {
    const CalypsoNode* structure;
    const uint8_t* data; // CALYPSO_RECORD_SIZE bytes
} CalypsoRecord;

typedef enum {
    // Intercode: environment and holder
    CalypsoKeyRoot,
    CalypsoKeyEnvApplicationVersionNumber,
    CalypsoKeyEnv,
    CalypsoKeyEnvNetworkId,
    CalypsoKeyEnvApplicationIssuerId,
    CalypsoKeyEnvApplicationValidityEndDate,
    CalypsoKeyEnvPayMethod,
    CalypsoKeyEnvAuthenticator,
    CalypsoKeyEnvSelectList,
    CalypsoKeyEnvData,
    CalypsoKeyEnvDataCardStatus,
    CalypsoKeyEnvData2,
    CalypsoKeyHolder,
    CalypsoKeyHolderName,
    CalypsoKeyHolderSurname,
    CalypsoKeyHolderForename,
    CalypsoKeyHolderBirth,
    CalypsoKeyHolderBirthDate,
    CalypsoKeyHolderBirthPlace,
    CalypsoKeyHolderBirthName,
    CalypsoKeyHolderIdNumber,
    CalypsoKeyHolderCountryAlpha,
    CalypsoKeyHolderCompany,
    CalypsoKeyHolderProfiles,
    CalypsoKeyHolderProfileBitmap,
    CalypsoKeyHolderNetworkId,
    CalypsoKeyHolderProfileNumber,
    CalypsoKeyHolderProfileDate,
    CalypsoKeyHolderData,
    CalypsoKeyHolderDataCardStatus,
    CalypsoKeyHolderDataTeleReglement,
    CalypsoKeyHolderDataResidence,
    CalypsoKeyHolderDataCommercialID,
    CalypsoKeyHolderDataWorkPlace,
    CalypsoKeyHolderDataStudyPlace,
    CalypsoKeyHolderDataSaleDevice,
    CalypsoKeyHolderDataAuthenticator,
    CalypsoKeyHolderDataProfileStartDate1,
    CalypsoKeyHolderDataProfileStartDate2,
    CalypsoKeyHolderDataProfileStartDate3,
    CalypsoKeyHolderDataProfileStartDate4,
    // Intercode: contracts
    CalypsoKeyContract,
    CalypsoKeyContractNetworkId,
    CalypsoKeyContractProvider,
    CalypsoKeyContractTariff,
    CalypsoKeyContractSerialNumber,
    CalypsoKeyContractCustomerInfoBitmap,
    CalypsoKeyContractCustomerProfile,
    CalypsoKeyContractCustomerNumber,
    CalypsoKeyContractPassengerInfoBitmap,
    CalypsoKeyContractPassengerClass,
    CalypsoKeyContractPassengerTotal,
    CalypsoKeyContractVehicleClassAllowed,
    CalypsoKeyContractPaymentPointer,
    CalypsoKeyContractPayMethod,
    CalypsoKeyContractServices,
    CalypsoKeyContractPriceAmount,
    CalypsoKeyContractPriceUnit,
    CalypsoKeyContractRestrictionBitmap,
    CalypsoKeyContractRestrictStart,
    CalypsoKeyContractRestrictEnd,
    CalypsoKeyContractRestrictDay,
    CalypsoKeyContractRestrictTimeCode,
    CalypsoKeyContractRestrictCode,
    CalypsoKeyContractRestrictProduct,
    CalypsoKeyContractRestrictLocation,
    CalypsoKeyContractValidityInfoBitmap,
    CalypsoKeyContractValidityStartDate,
    CalypsoKeyContractValidityStartTime,
    CalypsoKeyContractValidityEndDate,
    CalypsoKeyContractValidityEndTime,
    CalypsoKeyContractValidityDuration,
    CalypsoKeyContractValidityLimiteDate,
    CalypsoKeyContractValidityZones,
    CalypsoKeyContractValidityJourneys,
    CalypsoKeyContractPeriodJourneys,
    CalypsoKeyContractJourneyData,
    CalypsoKeyContractJourneyOrigin,
    CalypsoKeyContractJourneyDestination,
    CalypsoKeyContractJourneyRouteNumbers,
    CalypsoKeyContractJourneyRouteVariants,
    CalypsoKeyContractJourneyRun,
    CalypsoKeyContractJourneyVia,
    CalypsoKeyContractJourneyDistance,
    CalypsoKeyContractJourneyInterchanges,
    CalypsoKeyContractSaleData,
    CalypsoKeyContractValiditySaleDate,
    CalypsoKeyContractValiditySaleTime,
    CalypsoKeyContractValiditySaleAgent,
    CalypsoKeyContractValiditySaleDevice,
    CalypsoKeyContractStatus,
    CalypsoKeyContractLoyaltyPoints,
    CalypsoKeyContractAuthenticator,
    CalypsoKeyContractData,
    // Intercode: events
    CalypsoKeyEventDateStamp,
    CalypsoKeyEventTimeStamp,
    CalypsoKeyEventBitmap,
    CalypsoKeyEventDisplayData,
    CalypsoKeyEventNetworkId,
    CalypsoKeyEventCode,
    CalypsoKeyEventResult,
    CalypsoKeyEventServiceProvider,
    CalypsoKeyEventNotokCounter,
    CalypsoKeyEventSerialNumber,
    CalypsoKeyEventDestination,
    CalypsoKeyEventLocationId,
    CalypsoKeyEventLocationGate,
    CalypsoKeyEventDevice,
    CalypsoKeyEventRouteNumber,
    CalypsoKeyEventRouteVariant,
    CalypsoKeyEventJourneyRun,
    CalypsoKeyEventVehicleId,
    CalypsoKeyEventVehicleClass,
    CalypsoKeyEventLocationType,
    CalypsoKeyEventEmployee,
    CalypsoKeyEventLocationReference,
    CalypsoKeyEventJourneyInterchanges,
    CalypsoKeyEventPeriodJourneys,
    CalypsoKeyEventTotalJourneys,
    CalypsoKeyEventJourneyDistance,
    CalypsoKeyEventPriceAmount,
    CalypsoKeyEventPriceUnit,
    CalypsoKeyEventContractPointer,
    CalypsoKeyEventAuthenticator,
    CalypsoKeyEventData,
    CalypsoKeyEventDataDateFirstStamp,
    CalypsoKeyEventDataTimeFirstStamp,
    CalypsoKeyEventDataSimulation,
    CalypsoKeyEventDataTrip,
    CalypsoKeyEventDataRouteDirection,
    // Opus: environment and holder (the rest is shared with the cards above)
    CalypsoKeyEnvData_CardUtilisation,
    CalypsoKeyEnvData4,
    CalypsoKeyEnvUnknownA,
    CalypsoKeyEnvUnknownB,
    CalypsoKeyEnvUnknownC,
    CalypsoKeyHolderBirthBitmap,
    CalypsoKeyHolderBirthUnknownA,
    CalypsoKeyHolderProfilesList,
    CalypsoKeyHolderProfile,
    CalypsoKeyHolderProfileUnknownA,
    CalypsoKeyHolderData_Language,
    CalypsoKeyHolderUnknownA,
    CalypsoKeyHolderUnknownB,
    CalypsoKeyHolderUnknownC,
    CalypsoKeyHolderUnknownD,
    CalypsoKeyHolderUnknownE,
    // Opus: contracts (the rest is shared with the cards above)
    CalypsoKeyContractDataSaleAgent,
    CalypsoKeyContractDataSaleSecureDevice,
    CalypsoKeyContractDataSaleDate,
    CalypsoKeyContractDataSaleTime,
    CalypsoKeyContractDataReloadDate,
    CalypsoKeyContractDataValidityLimitDate,
    CalypsoKeyContractDataEndInhibitionDate,
    CalypsoKeyContractDataInhibition,
    CalypsoKeyContractDataUsed,
    CalypsoKeyContractUnknownE,
    CalypsoKeyContractUnknownF,
    CalypsoKeyContractUnknownG,
    // Opus: events (the rest is shared with the cards above)
    CalypsoKeyEventUnknownX,
    CalypsoKeyEvent,
    CalypsoKeyEventUnknownA,
    CalypsoKeyEventUnknownD,
    CalypsoKeyEventUnknownE,
    CalypsoKeyEventUnknownG,
    CalypsoKeyEventUnknownH,
    CalypsoKeyEventUnknownI,
    // Rav-Kav: environment (the rest is shared with the cards above)
    CalypsoKeyEnvCountry,
    CalypsoKeyEnvIssuer,
    CalypsoKeyEnvApplicationNumber,
    CalypsoKeyEnvDateOfIssue,
    CalypsoKeyEnvEndValidity,
    CalypsoKeyEnvBCDDate,
    // Rav-Kav: contracts (the rest is shared with the cards above)
    CalypsoKeyContractVersion,
    CalypsoKeyContractStartDate,
    CalypsoKeyContractSaleDate,
    CalypsoKeyContractSaleDevice,
    CalypsoKeyContractSaleNumber,
    CalypsoKeyContractInterchange,
    CalypsoKeyContractUnknownA,
    CalypsoKeyContractRestrictDuration,
    CalypsoKeyContractEndDate,
    CalypsoKeyContractDuration,
    CalypsoKeyContractUnknownB,
    CalypsoKeyContractUnknownC,
    CalypsoKeyContractUnknownD,
    // Rav-Kav: events (the rest is shared with the cards above)
    CalypsoKeyEventVersion,
    CalypsoKeyEventContractID,
    CalypsoKeyEventAreaID,
    CalypsoKeyEventType,
    CalypsoKeyEventTime,
    CalypsoKeyEventInterchangeFlag,
    CalypsoKeyEventFirstTime,
    CalypsoKeyLocation,
    CalypsoKeyEventLocationID,
    CalypsoKeyEventStopEnRoute,
    CalypsoKeyEventUnknownB,
    CalypsoKeyEventVehicleID,
    CalypsoKeyEventUnknownC,
    CalypsoKeyEventExtension,
    CalypsoKeyEventRouteSystem,
    CalypsoKeyEventfareCode,
    CalypsoKeyEventDebitAmount,
    CalypsoKeyEventUnknownF,
    // France, Mobib and Lisboa Viva (the rest is shared with the cards above)
    CalypsoKeyUnknown,
    CalypsoKeyContractJourneyOrigin2,
    CalypsoKeyContractJourneyDestination2,
    CalypsoKeyContractSold,
    CalypsoKeyContractDebit,
    CalypsoKeyContractPeriodUnits,
    CalypsoKeyEventPassengers,
    CalypsoKeyEventLocationIdBus,
    CalypsoKeyCount,
} CalypsoKey;

_Static_assert(CalypsoKeyCount <= UINT8_MAX + 1, "CalypsoNode.key is too small");

extern const CalypsoNode intercode_env_holder_structure[];
extern const CalypsoNode intercode_contract_structure[];
extern const CalypsoNode intercode_contract_structure_20[];
extern const CalypsoNode intercode_contract_structure_46[];
extern const CalypsoNode intercode_contract_structure_other[];
extern const CalypsoNode intercode_event_structure[];

extern const CalypsoNode opus_env_holder_structure[];
extern const CalypsoNode opus_contract_structure[];
extern const CalypsoNode opus_event_structure[];

extern const CalypsoNode ravkav_env_holder_structure[];
extern const CalypsoNode ravkav_contract_structure[];
extern const CalypsoNode ravkav_event_structure[];

extern const CalypsoNode mobib_contract_structure_3[];
extern const CalypsoNode mobib_contract_structure_4[];
extern const CalypsoNode mobib_event_structure_2[];
extern const CalypsoNode mobib_event_structure_3[];

extern const CalypsoNode viva_contract_structure[];
extern const CalypsoNode viva_event_structure[];

/* Read up to 32 bits. The bits past the end of the record read as 0 */
uint32_t calypso_get_bits(const uint8_t* data, size_t offset, size_t size);

/* Read digits of 4 bits */
int calypso_get_digits(const uint8_t* data, size_t offset, size_t count);

/* Read a field. When the record does not have it, returns false and sets the value to 0 */
bool calypso_get(const CalypsoRecord* record, CalypsoKey key, int* value);

/* Read a date. When the record does not have it, returns false and leaves the date alone */
bool calypso_get_date(const CalypsoRecord* record, CalypsoKey key, DateTime* date);

/* Read a date and its time of day. A missing one counts as 0 */
void calypso_get_date_time(
    const CalypsoRecord* record,
    CalypsoKey date_key,
    CalypsoKey time_key,
    DateTime* date);

/* Dates are counted in days from 1997-01-01 */
void calypso_days_to_date(uint32_t days, DateTime* date);
