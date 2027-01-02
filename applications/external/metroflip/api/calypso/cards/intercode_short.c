#include "../calypso_structure.h"

/* The shorter contracts of the French networks, from Metrodroid (GPLv3+), Copyright 2018 Google. The
 * contract list of the card tells which contract has which structure */

// clang-format off

// The first nodes of all of them. What follows is the last item of the bitmap
#define SHORT_CONTRACT                                                         \
    CONTAINER(Root, 1),                                                        \
        BITMAP(Contract, 7),                                                   \
            FINAL(ContractProvider, 8),                                        \
            FINAL(ContractTariff, 16),                                         \
            FINAL(ContractSerialNumber, 32),                                   \
            FINAL(ContractPassengerClass, 8),                                  \
            BITMAP(ContractValidityInfoBitmap, 2),                             \
                FINAL(ContractValidityStartDate, 14),                          \
                FINAL(ContractValidityEndDate, 14),                            \
            FINAL(ContractStatus, 8)

#define SHORT_CONTRACT_DATA                                                    \
                CONTAINER(Unknown, 3),                                         \
                    FINAL(ContractJourneyOrigin, 16),                          \
                    FINAL(ContractJourneyVia, 16),                             \
                    FINAL(ContractJourneyDestination, 16),                     \
                CONTAINER(Unknown, 2),                                         \
                    FINAL(ContractJourneyOrigin2, 16),                         \
                    FINAL(ContractJourneyDestination2, 16),                    \
                FINAL(ContractValidityZones, 16),                              \
                CONTAINER(ContractSaleData, 3),                                \
                    FINAL(ContractValiditySaleDate, 14),                       \
                    FINAL(ContractValiditySaleDevice, 16),                     \
                    FINAL(ContractValiditySaleAgent, 8),                       \
                CONTAINER(Unknown, 3),                                         \
                    FINAL(ContractPayMethod, 11),                              \
                    FINAL(ContractPriceAmount, 16),                            \
                    FINAL(Unknown, 1), /* with a receipt */                    \
                FINAL(ContractPassengerTotal, 6),                              \
                CONTAINER(Unknown, 2),                                         \
                    FINAL(Unknown, 14), /* end of the period */                \
                    FINAL(Unknown, 6), /* sold for the period */               \
                CONTAINER(Unknown, 2),                                         \
                    FINAL(ContractSold, 8), /* what the counter started with */ \
                    FINAL(ContractDebit, 5), /* what a trip takes from it */   \
                FINAL(ContractVehicleClassAllowed, 4),                         \
                FINAL(Unknown, 5) /* linked contract */

const CalypsoNode intercode_contract_structure_20[] = {
    SHORT_CONTRACT,
            BITMAP(ContractData, 10),
                SHORT_CONTRACT_DATA,
};

const CalypsoNode intercode_contract_structure_46[] = {
    SHORT_CONTRACT,
            BITMAP(ContractData, 17),
                SHORT_CONTRACT_DATA,
                FINAL(ContractValidityStartTime, 11),
                FINAL(ContractValidityEndTime, 11),
                FINAL(Unknown, 14), // end of the inhibition
                FINAL(ContractValidityLimiteDate, 14),
                FINAL(Unknown, 28), // line
                FINAL(ContractValidityJourneys, 16),
                FINAL(Unknown, 32), // secure device of the sale
};

const CalypsoNode intercode_contract_structure_other[] = {
    SHORT_CONTRACT,
            FINAL(ContractData, 0),
};

// clang-format on
