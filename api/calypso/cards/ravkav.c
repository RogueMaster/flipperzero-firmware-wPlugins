#include "../calypso_structure.h"

// clang-format off

const CalypsoNode ravkav_env_holder_structure[] = {
    CONTAINER(Root, 8),
        FINAL(EnvApplicationVersionNumber, 3), // Numéro de version de l’application Billettique
        FINAL(EnvCountry, 12), // Identification du réseau
        FINAL(EnvIssuer, 8), // Issuer
        FINAL(EnvApplicationNumber, 26), // Application Number
        FINAL(EnvDateOfIssue, 14), // Date of issue
        FINAL(EnvEndValidity, 14), // End Validity
        FINAL(EnvPayMethod, 3), // Payment method
        FINAL(EnvBCDDate, 32), // Birth Date
};

const CalypsoNode ravkav_contract_structure[] = {
    CONTAINER(Root, 9),
        FINAL(ContractVersion, 3), // Version
        FINAL(ContractStartDate, 14), // Start Date
        FINAL(ContractProvider, 8), // Provider
        FINAL(ContractTariff, 11), // Tariff
        FINAL(ContractSaleDate, 14), // Sale Date
        FINAL(ContractSaleDevice, 12), // Sale Device
        FINAL(ContractSaleNumber, 10), // Sale Number
        FINAL(ContractInterchange, 1), // Contract Interchange
        BITMAP(Contract, 9),
            FINAL(ContractUnknownA, 5), // Unknown A
            FINAL(ContractRestrictCode, 5), // Restrict Code
            FINAL(ContractRestrictDuration, 6), // Restrict Duration
            FINAL(ContractEndDate, 14), // End Date
            FINAL(ContractDuration, 8), // Duration
            FINAL(ContractUnknownB, 32), // Unknown B
            FINAL(ContractUnknownC, 6), // Unknown C
            FINAL(ContractUnknownD, 32), // Unknown D
            FINAL(ContractUnknownE, 32), // Unknown E
};

const CalypsoNode ravkav_event_structure[] = {
    CONTAINER(Root, 11),
        FINAL(EventVersion, 3), // Version Number
        FINAL(EventServiceProvider, 8), // Service provider
        FINAL(EventContractID, 4), // Contract ID
        FINAL(EventAreaID, 4), // Area ID
        FINAL(EventType, 4), // Event Type
        FINAL(EventTime, 30), // Event Time
        FINAL(EventInterchangeFlag, 1), // Event Interchange flag
        FINAL(EventFirstTime, 30), // Event First Time
        FINAL(EventUnknownA, 32), // Unknown A
        BITMAP(Location, 7),
            FINAL(EventLocationID, 16), // Location ID
            FINAL(EventRouteNumber, 16), // Route Number
            FINAL(EventStopEnRoute, 8), // Stop En Route
            FINAL(EventUnknownB, 12), // Unknown B
            FINAL(EventVehicleID, 14), // Vehicle ID
            FINAL(EventUnknownC, 4), // Unknown C
            FINAL(EventUnknownD, 8), // Unknown D
        BITMAP(EventExtension, 3),
            CONTAINER(EventData, 3),
                FINAL(EventRouteSystem, 10), // Route System
                FINAL(EventfareCode, 8), // fare Code
                FINAL(EventDebitAmount, 16), // Debit Amount
            FINAL(EventUnknownE, 32), // Unknown C
            FINAL(EventUnknownF, 32), // Unknown D
};

// clang-format on
