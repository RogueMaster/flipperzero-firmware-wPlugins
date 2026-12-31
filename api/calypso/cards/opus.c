#include "../calypso_structure.h"

// clang-format off

const CalypsoNode opus_env_holder_structure[] = {
    CONTAINER(Root, 3),
        FINAL(EnvApplicationVersionNumber, 6), // Numéro de version de l’application Billettique
        BITMAP(Env, 7),
            FINAL(EnvNetworkId, 24), // Identification du réseau
            FINAL(EnvApplicationIssuerId, 8), // Identification de l’émetteur de l’application
            FINAL(EnvApplicationValidityEndDate, 14), // Date de fin de validité de l’application
            BITMAP(EnvData, 4),
                FINAL(EnvDataCardStatus, 1), // Statut de la carte
                FINAL(EnvData2, 0), // Données complémentaires
                FINAL(EnvData_CardUtilisation, 1), // Utilisation de la carte
                FINAL(EnvData4, 0), // Données complémentaires
            FINAL(EnvUnknownA, 0), // Unknown A
            FINAL(EnvUnknownB, 0), // Unknown B
            FINAL(EnvUnknownC, 0), // Unknown C
        BITMAP(Holder, 8),
            BITMAP(HolderBirthBitmap, 2),
                FINAL(HolderBirthDate, 32), // Date de naissance
                FINAL(HolderBirthUnknownA, 0), // Unknown A
            REPEATER(HolderProfilesList, 4),
                BITMAP(HolderProfile, 3),
                    FINAL(HolderProfileNumber, 6), // Numéro de profil
                    FINAL(HolderProfileDate, 14), // Date de profil
                    FINAL(HolderProfileUnknownA, 0), // Unknown A
            FINAL(HolderData_Language, 6), // Langue de l'utilisateur
            FINAL(HolderUnknownA, 0), // Unknown A
            FINAL(HolderUnknownB, 0), // Unknown B
            FINAL(HolderUnknownC, 0), // Unknown C
            FINAL(HolderUnknownD, 0), // Unknown D
            FINAL(HolderUnknownE, 0), // Unknown E
};

const CalypsoNode opus_contract_structure[] = {
    CONTAINER(Root, 1),
        BITMAP(Contract, 7),
            FINAL(ContractProvider, 8), // Acteur ou groupe d’acteurs ayant dèfini et assurant le service pour le contrat
            FINAL(ContractTariff, 16), // Code tarif du contrat
            BITMAP(ContractValidityInfoBitmap, 2),
                FINAL(ContractValidityStartDate, 14), // Date de début de validité du contrat
                FINAL(ContractValidityEndDate, 14), // Date de fin de validité du contrat
            BITMAP(ContractData, 9),
                FINAL(ContractDataSaleAgent, 8), // Acteur ayant effectué la dernière vente sur le contrat
                FINAL(ContractDataSaleSecureDevice, 32), // Numéro du SAM utilisé pour charger le contrat
                FINAL(ContractDataSaleDate, 14), // Date de chargement initial du contrat
                FINAL(ContractDataSaleTime, 11), // Heure de chargement initial du contrat
                FINAL(ContractDataReloadDate, 14), // Date de rechargement du contrat
                FINAL(ContractDataValidityLimitDate, 14), // Date limite pour une première utilisation du contrat
                FINAL(ContractDataEndInhibitionDate, 14), // Date jusqu’à laquelle la prèsence du contrat dans une liste de suspension est ignorée
                FINAL(ContractDataInhibition, 1), // Contrat invalide
                FINAL(ContractDataUsed, 1), // Contrat déjà validé au moins une fois
            FINAL(ContractUnknownE, 0), // Unknown E
            FINAL(ContractUnknownF, 0), // Unknown F
            FINAL(ContractUnknownG, 0), // Unknown G
};

const CalypsoNode opus_event_structure[] = {
    CONTAINER(Root, 4),
        FINAL(EventDateStamp, 14), // Event date
        FINAL(EventTimeStamp, 11), // Event time
        FINAL(EventUnknownX, 19), // Unknown X
        BITMAP(Event, 9),
            FINAL(EventUnknownA, 8), // Unknown A
            FINAL(EventResult, 8), // Code Résultat
            FINAL(EventServiceProvider, 8), // Identité de l’exploitant
            FINAL(EventLocationId, 16), // Lieu de l’événement
            FINAL(EventRouteNumber, 16), // Référence de la ligne
            FINAL(EventUnknownD, 16), // Unknown D
            FINAL(EventUnknownE, 16), // Unknown E
            FINAL(EventContractPointer, 5), // Référence du contrat concerné
            BITMAP(EventData, 7),
                FINAL(EventDataDateFirstStamp, 14), // Date de la première montée
                FINAL(EventDataTimeFirstStamp, 11), // Heure de la première montée
                FINAL(EventDataSimulation, 1), // Simulation
                FINAL(EventDataRouteDirection, 4), // Sens
                FINAL(EventUnknownG, 4), // Unknown G
                FINAL(EventUnknownH, 4), // Unknown H
                FINAL(EventUnknownI, 4), // Unknown I
};

// clang-format on
