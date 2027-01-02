#include "intercode.h"
#include "../calypso_structure.h"

// clang-format off

const CalypsoNode intercode_env_holder_structure[] = {
    CONTAINER(Root, 3),
        FINAL(EnvApplicationVersionNumber, 6), // Numéro de version de l’application Billettique
        BITMAP(Env, 7),
            FINAL(EnvNetworkId, 24), // Identification du réseau
            FINAL(EnvApplicationIssuerId, 8), // Identification de l’émetteur de l’application
            FINAL(EnvApplicationValidityEndDate, 14), // Date de fin de validité de l’application
            FINAL(EnvPayMethod, 11), // Code mode de paiement
            FINAL(EnvAuthenticator, 16), // Code de contrôle de l’intégrité des données
            FINAL(EnvSelectList, 32), // Bitmap de tableau de paramètre multiple
            CONTAINER(EnvData, 2),
                FINAL(EnvDataCardStatus, 1), // Statut de la carte
                FINAL(EnvData2, 0), // Données complémentaires
        BITMAP(Holder, 8),
            BITMAP(HolderName, 2),
                FINAL(HolderSurname, 85), // Nom du porteur
                FINAL(HolderForename, 85), // Prénom de naissance du porteur
            BITMAP(HolderBirth, 2),
                FINAL(HolderBirthDate, 32), // Date de naissance
                FINAL(HolderBirthPlace, 115), // Lieu de naissance (23 caractères)
            FINAL(HolderBirthName, 85), // Nom de naissance du porteur (17 caractères)
            FINAL(HolderIdNumber, 32), // Identifiant Porteur
            FINAL(HolderCountryAlpha, 24), // Pays du titulaire
            FINAL(HolderCompany, 32), // Société du titulaire
            REPEATER(HolderProfiles, 4),
                BITMAP(HolderProfileBitmap, 3),
                    FINAL(HolderNetworkId, 24), // Réseau
                    FINAL(HolderProfileNumber, 8), // Numéro du statut
                    FINAL(HolderProfileDate, 14), // Date de fin de validité du statut
            BITMAP(HolderData, 12),
                FINAL(HolderDataCardStatus, 4), // Type de carte
                FINAL(HolderDataTeleReglement, 4), // Télérèglement
                FINAL(HolderDataResidence, 17), // Ville du domicile
                FINAL(HolderDataCommercialID, 6), // Produit carte
                FINAL(HolderDataWorkPlace, 17), // Lieu de travail
                FINAL(HolderDataStudyPlace, 17), // Lieu d'étude
                FINAL(HolderDataSaleDevice, 16), // Numéro logique de SAM
                FINAL(HolderDataAuthenticator, 16), // Signature
                FINAL(HolderDataProfileStartDate1, 14), // Date de début de validité du statut
                FINAL(HolderDataProfileStartDate2, 14), // Date de début de validité du statut
                FINAL(HolderDataProfileStartDate3, 14), // Date de début de validité du statut
                FINAL(HolderDataProfileStartDate4, 14), // Date de début de validité du statut
};

const CalypsoNode intercode_contract_structure[] = {
    CONTAINER(Root, 1),
        BITMAP(Contract, 20),
            FINAL(ContractNetworkId, 24), // Identification du réseau
            FINAL(ContractProvider, 8), // Identification de l’exploitant
            FINAL(ContractTariff, 16), // Code tarif
            FINAL(ContractSerialNumber, 32), // Numéro TCN
            BITMAP(ContractCustomerInfoBitmap, 2),
                FINAL(ContractCustomerProfile, 6), // Statut du titulaire ou Taux de réduction applicable
                FINAL(ContractCustomerNumber, 32), // Numéro de client
            BITMAP(ContractPassengerInfoBitmap, 2),
                FINAL(ContractPassengerClass, 8), // Classe de service des voyageurs
                FINAL(ContractPassengerTotal, 8), // Nombre total de voyageurs
            FINAL(ContractVehicleClassAllowed, 6), // Classes de véhicule autorisé
            FINAL(ContractPaymentPointer, 32), // Pointeurs sur les événements de paiement
            FINAL(ContractPayMethod, 11), // Code mode de paiement
            FINAL(ContractServices, 16), // Services autorisés
            FINAL(ContractPriceAmount, 16), // Montant total
            FINAL(ContractPriceUnit, 16), // Code de monnaie
            BITMAP(ContractRestrictionBitmap, 7),
                FINAL(ContractRestrictStart, 11),
                FINAL(ContractRestrictEnd, 11),
                FINAL(ContractRestrictDay, 8),
                FINAL(ContractRestrictTimeCode, 8),
                FINAL(ContractRestrictCode, 8), // Code de restriction
                FINAL(ContractRestrictProduct, 16), // Produit de restriction
                FINAL(ContractRestrictLocation, 16), // Référence du lieu de restriction
            BITMAP(ContractValidityInfoBitmap, 9),
                FINAL(ContractValidityStartDate, 14), // Date de début de validité
                FINAL(ContractValidityStartTime, 11), // Heure de début de validité
                FINAL(ContractValidityEndDate, 14), // Date de fin de validité
                FINAL(ContractValidityEndTime, 11), // Heure de fin de validité
                FINAL(ContractValidityDuration, 8), // Durée de validité
                FINAL(ContractValidityLimiteDate, 14), // Date limite de première utilisation
                FINAL(ContractValidityZones, 8), // Numéros des zones autorisées
                FINAL(ContractValidityJourneys, 16), // Nombre de voyages autorisés
                FINAL(ContractPeriodJourneys, 16), // Nombre de voyages autorisés par période
            BITMAP(ContractJourneyData, 8),
                FINAL(ContractJourneyOrigin, 16), // Code lieu d’origine
                FINAL(ContractJourneyDestination, 16), // Code lieu de destination
                FINAL(ContractJourneyRouteNumbers, 16), // Numéros des lignes autorisées
                FINAL(ContractJourneyRouteVariants, 8), // Variantes aux numéros des lignes autorisées
                FINAL(ContractJourneyRun, 16), // Référence du voyage
                FINAL(ContractJourneyVia, 16), // Code lieu du via
                FINAL(ContractJourneyDistance, 16), // Distance
                FINAL(ContractJourneyInterchanges, 8), // Nombre de correspondances autorisées
            BITMAP(ContractSaleData, 4),
                FINAL(ContractValiditySaleDate, 14), // Date de vente
                FINAL(ContractValiditySaleTime, 11), // Heure de vente
                FINAL(ContractValiditySaleAgent, 8), // Identification de l’exploitant de vente
                FINAL(ContractValiditySaleDevice, 16), // Identification du terminal de vente
            FINAL(ContractStatus, 8), // État du contrat
            FINAL(ContractLoyaltyPoints, 16), // Nombre de points de fidélité
            FINAL(ContractAuthenticator, 16), // Code de contrôle de l’intégrité des données
            FINAL(ContractData, 0), // Données complémentaires
};

const CalypsoNode intercode_event_structure[] = {
    CONTAINER(Root, 3),
        FINAL(EventDateStamp, 14), // Date de l’événement
        FINAL(EventTimeStamp, 11), // Heure de l’événement
        BITMAP(EventBitmap, 28),
            FINAL(EventDisplayData, 8), // Données pour l’affichage
            FINAL(EventNetworkId, 24), // Réseau
            FINAL(EventCode, 8), // Nature de l’événement
            FINAL(EventResult, 8), // Code Résultat
            FINAL(EventServiceProvider, 8), // Identité de l’exploitant
            FINAL(EventNotokCounter, 8), // Compteur événements anormaux
            FINAL(EventSerialNumber, 24), // Numéro de série de l’événement
            FINAL(EventDestination, 16), // Destination de l’usager
            FINAL(EventLocationId, 16), // Lieu de l’événement
            FINAL(EventLocationGate, 8), // Identification du passage
            FINAL(EventDevice, 16), // Identificateur de l’équipement
            FINAL(EventRouteNumber, 16), // Référence de la ligne
            FINAL(EventRouteVariant, 8), // Référence d’une variante de la ligne
            FINAL(EventJourneyRun, 16), // Référence de la mission
            FINAL(EventVehicleId, 16), // Identificateur du véhicule
            FINAL(EventVehicleClass, 8), // Type de véhicule utilisé
            FINAL(EventLocationType, 5), // Type d’endroit (gare, arrêt de bus)
            FINAL(EventEmployee, 240), // Code de l’employé impliqué
            FINAL(EventLocationReference, 16), // Référence du lieu de l’événement
            FINAL(EventJourneyInterchanges, 8), // Nombre de correspondances
            FINAL(EventPeriodJourneys, 16), // Nombre de voyage effectué
            FINAL(EventTotalJourneys, 16), // Nombre total de voyage autorisé
            FINAL(EventJourneyDistance, 16), // Distance parcourue
            FINAL(EventPriceAmount, 16), // Montant en jeu lors de l’événement
            FINAL(EventPriceUnit, 16), // Unité de montant en jeu
            FINAL(EventContractPointer, 5), // Référence du contrat concerné
            FINAL(EventAuthenticator, 16), // Code de sécurité
            BITMAP(EventData, 5),
                FINAL(EventDataDateFirstStamp, 14), // Date de la première montée
                FINAL(EventDataTimeFirstStamp, 11), // Heure de la première montée
                FINAL(EventDataSimulation, 1), // Dernière validation (0=normal, 1=dégradé)
                FINAL(EventDataTrip, 2), // Tronçon
                FINAL(EventDataRouteDirection, 2), // Sens
};

// clang-format on

const char* get_intercode_string_transition_type(int transition) {
    switch(transition) {
    case 0x1:
        return "Entry (First validation)";
    case 0x2:
        return "Exit";
    case 0x3:
        return "Validation";
    case 0x4:
        return "Inspection";
    case 0x5:
        return "Test validation";
    case 0x6:
        return "Entry (Interchange)";
    case 0x7:
        return "Exit (Interchange)";
    case 0x9:
        return "Validation cancelled";
    case 0xA:
        return "Entry (Public road)";
    case 0xB:
        return "Exit (Public road)";
    case 0xD:
        return "Distribution";
    case 0xF:
        return "Invalidation";
    default: {
        // Use static buffer to avoid memory leak
        static char transition_str[8];
        snprintf(transition_str, sizeof(transition_str), "%d", transition);
        return transition_str;
    }
    }
}

const char* get_intercode_string_transport_type(int type) {
    switch(type) {
    case URBAN_BUS:
        return "Urban Bus";
    case INTERURBAN_BUS:
        return "Interurban Bus";
    case METRO:
        return "Metro";
    case TRAM:
        return "Tram";
    case COMMUTER_TRAIN:
        return "Train";
    case PARKING:
        return "Parking";
    default:
        return "Unknown";
    }
}

const char* get_intercode_string_pay_method(int pay_method) {
    switch(pay_method) {
    case 0x30:
        return "Apple Pay/Google Pay";
    case 0x80:
        return "Debit PME";
    case 0x90:
        return "Cash";
    case 0xA0:
        return "Mobility Check";
    case 0xB3:
        return "Payment Card";
    case 0xA4:
        return "Check";
    case 0xA5:
        return "Vacation Check";
    case 0xB7:
        return "Telepayment";
    case 0xD0:
        return "Remote Payment";
    case 0xD7:
        return "Voucher, Prepayment, Exchange Voucher, Travel Voucher";
    case 0xD9:
        return "Discount Voucher";
    default:
        return "Unknown";
    }
}

const char* get_intercode_string_event_result(int result) {
    switch(result) {
    case 0x0:
        return "OK";
    case 0x7:
        return "Transfer / Dysfunction";
    case 0x8:
        return "Disabled due to fraud";
    case 0x9:
        return "Disabled due to monetary fraud";
    case 0xA:
        return "Invalidation impossible";
    case 0x30:
        return "Double validation (Entry)";
    case 0x31:
        return "Invalid zone";
    case 0x32:
        return "Contract expired";
    case 0x33:
        return "Double validation (Exit)";
    default: {
        // Use static buffer to avoid memory leak
        static char result_str[8];
        snprintf(result_str, sizeof(result_str), "%d", result);
        return result_str;
    }
    }
}

const char* get_intercode_string_version(int version) {
    // version is a 6 bits int
    // if the first 3 bits are 000, it's a 1.x version
    // if the first 3 bits are 001, it's a 2.x version
    // else, it's unknown
    int major = (version >> 3) & 0x07;
    if(major == 0) {
        return "Intercode I";
    } else if(major == 1) {
        return "Intercode II";
    }
    return "Unknown";
}

int get_intercode_string_subversion(int version) {
    // subversion is a 3 bits int
    return version & 0x07;
}

const char* get_intercode_string_holder_type(int card_status) {
    // b3 -> RFU
    // b2 -> linked to an organization
    // b1..b0 -> personalization status (0: anonymous, 1: identified, 2: personalized, 3: networkSpecific)
    int status = card_status & 0x03;
    switch(status) {
    case 0:
        return "Anonymous";
    case 1:
        return "Identified";
    case 2:
        return "Personalized";
    case 3:
        return "Network Specific";
    default:
        return "Unknown";
    }
}

bool is_intercode_string_holder_linked(int card_status) {
    // b3 -> RFU
    // b2 -> linked to an organization
    // b1..b0 -> personalization status (0: anonymous, 1: identified, 2: personalized, 3: networkSpecific)
    return card_status & 0x04;
}

const char* get_intercode_string_contract_status(int status) {
    switch(status) {
    case 0x0:
        return "Valid (never used)";
    case 0x1:
        return "Valid (used)";
    case 0x3:
        return "Renewal required";
    case 0xD:
        return "Not validable";
    case 0x13:
        return "Blocked";
    case 0x3F:
        return "Suspended";
    case 0x58:
        return "Invalid";
    case 0x7F:
        return "Refunded";
    case 0xFF:
        return "Erasable";
    default:
        return "Unknown";
    }
}
