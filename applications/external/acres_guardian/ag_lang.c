// ACRES Guardian - languages, region and alert settings.
// The Flipper's screen fonts are plain ASCII, so accents are left out on purpose.
// SPDX-License-Identifier: MIT
#include "acres_guardian.h"

#include <stdlib.h>

uint8_t ag_lang = AgLangEn;
uint8_t ag_region = AgRegionAmericas;
uint8_t ag_alerts_mode = AgAlertsFull;

#define AG_SETTINGS_PATH APP_DATA_PATH("settings.txt")

typedef struct {
    const char* en;
    const char* es;
    const char* fr;
    const char* pt;
} AgWord;

// English, Spanish, French, Portuguese. Keep each one short enough for a 128 px screen.
static const AgWord ag_words[] = {
    // main menu
    {"Quick Sweep (start here)",
     "Barrido rapido (empieza)",
     "Balayage rapide (debut)",
     "Varredura rapida (inicio)"},
    {"Bug Sweep: all bands", "Buscar microfonos", "Chercher micros espions", "Procurar escutas"},
    {"Sentry Mode", "Modo vigilancia", "Mode sentinelle", "Modo sentinela"},
    {"Spectrum", "Espectro", "Spectre", "Espectro"},
    {"Car Check", "Revisar el auto", "Verifier la voiture", "Verificar o carro"},
    {"Sub-GHz Monitor", "Monitor Sub-GHz", "Moniteur Sub-GHz", "Monitor Sub-GHz"},
    {"NFC Reader Detect", "Detectar lector NFC", "Detecter lecteur NFC", "Detectar leitor NFC"},
    {"125kHz Reader Detect",
     "Detectar lector 125kHz",
     "Detecter lecteur 125kHz",
     "Detectar leitor 125kHz"},
    {"Check My NFC Card",
     "Revisar mi tarjeta NFC",
     "Verifier ma carte NFC",
     "Verificar meu cartao"},
    {"Sleeve Test", "Probar funda", "Tester l'etui", "Testar capa"},
    {"IR Watch", "Vigilar infrarrojo", "Surveiller infrarouge", "Vigiar infravermelho"},
    {"Wi-Fi, BT & Camera >",
     "Wi-Fi, BT y camara >",
     "Wi-Fi, BT et camera >",
     "Wi-Fi, BT e camera >"},
    {"GPIO & 5V Power", "GPIO y 5V", "GPIO et 5V", "GPIO e 5V"},
    {"Findings Log", "Registro de hallazgos", "Journal des alertes", "Registro de achados"},
    {"Clear Findings Log", "Borrar registro", "Effacer le journal", "Apagar registro"},
    {"Settings & Language", "Ajustes e idioma", "Reglages et langue", "Ajustes e idioma"},
    {"Help & Limits", "Ayuda y limites", "Aide et limites", "Ajuda e limites"},
    {"About", "Acerca de", "A propos", "Sobre"},
    {"Boards on the GPIO", "Placas en el GPIO", "Cartes sur le GPIO", "Placas no GPIO"},
    // Wi-Fi board menu
    {"Check board", "Revisar placa", "Verifier la carte", "Verificar placa"},
    {"Wi-Fi networks", "Redes Wi-Fi", "Reseaux Wi-Fi", "Redes Wi-Fi"},
    {"Deauth attack alarm",
     "Alarma de ataque deauth",
     "Alarme attaque deauth",
     "Alarme ataque deauth"},
    {"Pwnagotchi detector", "Detector Pwnagotchi", "Detecteur Pwnagotchi", "Detector Pwnagotchi"},
    {"Drone Remote ID", "ID remoto de drones", "ID a distance drones", "ID remoto de drones"},
    {"Phones looking for Wi-Fi",
     "Telefonos buscando Wi-Fi",
     "Telephones cherchant Wi-Fi",
     "Celulares buscando Wi-Fi"},
    {"Wi-Fi beacons (new APs)",
     "Balizas Wi-Fi (nuevas)",
     "Balises Wi-Fi (nouvelles)",
     "Beacons Wi-Fi (novos)"},
    {"AirTag trackers", "Rastreadores AirTag", "Traceurs AirTag", "Rastreadores AirTag"},
    {"Smart glasses (Meta)", "Gafas inteligentes", "Lunettes connectees", "Oculos inteligentes"},
    {"Card skimmers (BT)", "Clonadores de tarjeta", "Skimmers de carte", "Clonadores de cartao"},
    {"Flock cameras", "Camaras Flock", "Cameras Flock", "Cameras Flock"},
    {"Other Flippers", "Otros Flippers", "Autres Flippers", "Outros Flippers"},
    {"All Bluetooth", "Todo Bluetooth", "Tout Bluetooth", "Todo Bluetooth"},
    {"Camera board motion", "Movimiento (camara)", "Mouvement (camera)", "Movimento (camera)"},
    // tool titles
    {"Quick Sweep", "Barrido rapido", "Balayage rapide", "Varredura rapida"},
    {"Bug Sweep", "Buscar microfonos", "Micros espions", "Procurar escutas"},
    {"Check My NFC Card", "Mi tarjeta NFC", "Ma carte NFC", "Meu cartao NFC"},
    // badges
    {"ALERT", "ALERTA", "ALERTE", "ALERTA"},
    {"SEEN", "VISTO", "VU", "VISTO"},
    // screen texts
    {"POSSIBLE JAMMING", "POSIBLE BLOQUEO", "BROUILLAGE POSSIBLE", "POSSIVEL BLOQUEIO"},
    {"READER FIELD!", "LECTOR ACTIVO!", "LECTEUR ACTIF!", "LEITOR ATIVO!"},
    {"No reader field", "Sin lector", "Aucun lecteur", "Sem leitor"},
    {"Seen %lu times  %lu Hz",
     "Visto %lu veces  %lu Hz",
     "Vu %lu fois  %lu Hz",
     "Visto %lu vezes  %lu Hz"},
    {"Seen %lu times", "Visto %lu veces", "Vu %lu fois", "Visto %lu vezes"},
    {"Found %lu  closest %d dBm",
     "Hallados %lu  max %d dBm",
     "Trouves %lu  max %d dBm",
     "Achados %lu  max %d dBm"},
    {"Found %lu", "Hallados %lu", "Trouves %lu", "Achados %lu"},
    {"5V pin: ON (OK to turn off)",
     "5V: SI (OK apaga)",
     "5V: OUI (OK coupe)",
     "5V: LIGADO (OK desliga)"},
    {"5V pin: off (OK to turn on)",
     "5V: no (OK enciende)",
     "5V: non (OK allume)",
     "5V: desligado (OK liga)"},
    {"checking...", "revisando...", "verification...", "verificando..."},
    {"RIGHT HERE", "AQUI MISMO", "ICI MEME", "BEM AQUI"},
    {"right here", "aqui mismo", "ici meme", "bem aqui"},
    {"close", "cerca", "proche", "perto"},
    {"nearby", "cercano", "a cote", "proximo"},
    {"near", "cerca", "pres", "perto"},
    {"far", "lejos", "loin", "longe"},
    {"here", "aqui", "ici", "aqui"},
    {"usual", "normal", "habituel", "normal"},
    {"yours", "tuyo", "a vous", "seu"},
    {"Pass %u  New: %u", "Pasada %u  Nuevos: %u", "Passe %u  Nouv: %u", "Passada %u  Novos: %u"},
    {"Pass %u  %u steps 300-928",
     "Pasada %u  %u pasos",
     "Passe %u  %u etapes",
     "Passada %u  %u passos"},
    {"Listening on every band.",
     "Escucha todas las bandas.",
     "Ecoute toutes les bandes.",
     "Ouvindo todas as faixas."},
    {"Walk the room slowly.",
     "Recorre el cuarto lento.",
     "Marchez lentement.",
     "Ande devagar pelo comodo."},
    {"No always-on signals.",
     "Sin senales constantes.",
     "Aucun signal permanent.",
     "Sem sinais constantes."},
    {"Bugs that send nonstop",
     "Los microfonos que emiten",
     "Les micros qui emettent",
     "Escutas que transmitem"},
    {"would show up here.",
     "sin parar saldrian aqui.",
     "sans arret seraient ici.",
     "sem parar aparecem aqui."},
    {"Cards checked: %lu", "Tarjetas: %lu", "Cartes: %lu", "Cartoes: %lu"},
    {"Seen: %lu", "Visto: %lu", "Vu: %lu", "Visto: %lu"},
    {"Bursts: %lu", "Rafagas: %lu", "Rafales: %lu", "Rajadas: %lu"},
    {"Tests: %lu", "Pruebas: %lu", "Tests: %lu", "Testes: %lu"},
    {"Ext radio  OK=reset peaks",
     "Radio ext  OK=borra picos",
     "Radio ext  OK=raz pics",
     "Radio ext  OK=zera picos"},
    {"300MHz .. 925MHz  OK=reset",
     "300..925 MHz  OK=borrar",
     "300..925 MHz  OK=raz",
     "300..925 MHz  OK=zerar"},
    {"Cameras? Use phone Sweep",
     "Camaras? Usa el telefono",
     "Cameras? Utilisez le tel.",
     "Cameras? Use o celular"},
    {"Starting...", "Iniciando...", "Demarrage...", "Iniciando..."},
    {"Welcome all.", "Bienvenidos.", "Bienvenue.", "Bem-vindos."},
    {"World peace.", "Paz mundial.", "Paix mondiale.", "Paz mundial."},
    // quick sweep stages
    {"Sub-GHz radio", "radio Sub-GHz", "radio Sub-GHz", "radio Sub-GHz"},
    {"NFC readers", "lectores NFC", "lecteurs NFC", "leitores NFC"},
    {"125 kHz readers", "lectores 125 kHz", "lecteurs 125 kHz", "leitores 125 kHz"},
    {"Infrared", "infrarrojo", "infrarouge", "infravermelho"},
    // status lines
    {"Radio not available", "Radio no disponible", "Radio indisponible", "Radio indisponivel"},
    {"Not enough memory", "Sin memoria", "Memoire pleine", "Sem memoria"},
    {"Looking for the board...",
     "Buscando la placa...",
     "Recherche de la carte...",
     "Procurando a placa..."},
    {"Card done. Remove it",
     "Listo. Retira la tarjeta",
     "Fini. Retirez la carte",
     "Pronto. Tire o cartao"},
    {"Watching for IR signals", "Vigilando senales IR", "Surveillance IR", "Vigiando sinais IR"},
    {"Walk around. OK=sweep", "Camina. OK=barrido", "Marchez. OK=balayage", "Ande. OK=varredura"},
    {"Walk around. OK=back", "Camina. OK=volver", "Marchez. OK=retour", "Ande. OK=voltar"},
    {"Top %s MHz %d dBm", "Mayor %s MHz %d dBm", "Max %s MHz %d dBm", "Maior %s MHz %d dBm"},
    {"This board has no Bluetooth",
     "Esta placa no tiene BT",
     "Cette carte n'a pas de BT",
     "Esta placa nao tem BT"},
    {"Sweeping 300-928 MHz...",
     "Barriendo 300-928 MHz...",
     "Balayage 300-928 MHz...",
     "Varrendo 300-928 MHz..."},
    {"Started over", "Reiniciado", "Recommence", "Reiniciado"},
    {"Something sends. Check the car",
     "Algo emite. Revisa el auto",
     "Un emetteur. Fouillez",
     "Algo transmite. Veja o carro"},
    {"Serial port busy", "Puerto serie ocupado", "Port serie occupe", "Porta serial ocupada"},
    {"Reading every band...",
     "Leyendo cada banda...",
     "Lecture des bandes...",
     "Lendo cada faixa..."},
    {"Quiet %lu:%02lu so far", "Silencio %lu:%02lu", "Calme %lu:%02lu", "Silencio %lu:%02lu"},
    {"OK: 5V on/off  Back: exit",
     "OK: 5V  Atras: salir",
     "OK: 5V  Retour: sortir",
     "OK: 5V  Voltar: sair"},
    {"Nothing to locate yet", "Nada que ubicar aun", "Rien a localiser", "Nada para achar ainda"},
    {"No board answered",
     "Ninguna placa respondio",
     "Aucune carte ne repond",
     "Nenhuma placa respondeu"},
    {"NFC is busy", "NFC ocupado", "NFC occupe", "NFC ocupado"},
    {"Listening for NFC readers",
     "Escuchando lectores NFC",
     "Ecoute lecteurs NFC",
     "Ouvindo leitores NFC"},
    {"Listening for 125 kHz readers",
     "Escuchando lectores 125k",
     "Ecoute lecteurs 125k",
     "Ouvindo leitores 125k"},
    {"Listening 779-849 MHz",
     "Escuchando 779-849 MHz",
     "Ecoute 779-849 MHz",
     "Ouvindo 779-849 MHz"},
    {"Learning the room %u/%u",
     "Aprende el cuarto %u/%u",
     "Apprend la piece %u/%u",
     "Aprendendo o comodo %u/%u"},
    {"Hold your next card", "Acerca otra tarjeta", "Approchez une carte", "Aproxime outro cartao"},
    {"Hold your card to the back",
     "Pon la tarjeta atras",
     "Carte contre le dos",
     "Cartao na parte de tras"},
    {"Hold it there... %u s", "Mantenla ahi... %u s", "Gardez-la... %u s", "Segure ai... %u s"},
    {"Checking %s", "Revisando %s", "Verification %s", "Verificando %s"},
    {"4 checks, all quiet  OK=again",
     "4 pruebas, todo bien  OK",
     "4 tests, tout calme  OK",
     "4 testes, tudo calmo  OK"},
    {"3. Card in sleeve? Press OK",
     "3. En la funda? Pulsa OK",
     "3. Dans l'etui? OK",
     "3. Na capa? Aperte OK"},
    {"2. Take the card away", "2. Aleja la tarjeta", "2. Eloignez la carte", "2. Afaste o cartao"},
    {"1. Hold card, no sleeve", "1. Tarjeta sin funda", "1. Carte sans etui", "1. Cartao sem capa"},
    {"%u of 4 marked  OK=again",
     "%u de 4 marcadas  OK",
     "%u sur 4 notes  OK",
     "%u de 4 marcados  OK"},
    {"%s: running", "%s: activo", "%s: en cours", "%s: ativo"},
    {"%s: restarted", "%s: reiniciado", "%s: relance", "%s: reiniciado"},
    {"%lu burst(s). A phone still on?",
     "%lu rafaga(s). Telefono on?",
     "%lu rafale(s). Tel allume?",
     "%lu rajada(s). Celular on?"},
    // band words
    {"cell tower", "antena celular", "antenne relais", "torre celular"},
    {"radio tower", "antena de radio", "antenne radio", "torre de radio"},
    {"govt radio", "radio oficial", "radio officielle", "radio oficial"},
    {"phone sends", "telefono emite", "tel emet", "celular emite"},
    {"meter/LoRa", "medidor/LoRa", "compteur/LoRa", "medidor/LoRa"},
    {"433 device", "aparato 433", "appareil 433", "aparelho 433"},
    {"2-way radio", "radio portatil", "talkie-walkie", "radio portatil"},
    {"ham radio", "radioaficionado", "radioamateur", "radioamador"},
    {"remote band", "banda control", "bande telecommande", "faixa controle"},
    {"868 device", "aparato 868", "appareil 868", "aparelho 868"},
    {"PMR radio", "radio PMR", "radio PMR", "radio PMR"},
    {"TETRA radio", "radio TETRA", "radio TETRA", "radio TETRA"},
    // dialogs and log
    {"Clear findings log?", "Borrar registro?", "Effacer le journal?", "Apagar registro?"},
    {"This deletes the saved\nlist of findings.",
     "Esto borra la lista\nguardada de hallazgos.",
     "Ceci efface la liste\ndes alertes.",
     "Isto apaga a lista\nsalva de achados."},
    {"Keep", "Guardar", "Garder", "Manter"},
    {"Clear", "Borrar", "Effacer", "Apagar"},
    {"(older lines on SD card)\n",
     "(lineas viejas en la SD)\n",
     "(anciennes lignes sur SD)\n",
     "(linhas antigas no SD)\n"},
    {"No findings yet.\n\nRun a tool and anything it\nnotices is saved here.\n",
     "Sin hallazgos aun.\n\nUsa una herramienta y lo\nque detecte se guarda aqui.\n",
     "Aucune alerte.\n\nLancez un outil: ce qu'il\nremarque est garde ici.\n",
     "Nenhum achado ainda.\n\nUse uma ferramenta e o que\nela notar fica salvo aqui.\n"},
    // settings
    {"Language", "Idioma", "Langue", "Idioma"},
    {"Region", "Region", "Region", "Regiao"},
    {"Alerts", "Alertas", "Alertes", "Alertas"},
    {"Americas", "America", "Ameriques", "Americas"},
    {"Europe/UK", "Europa/RU", "Europe/RU", "Europa/RU"},
    {"Buzz+light", "Vibra+luz", "Vibre+lumiere", "Vibra+luz"},
    {"Light only", "Solo luz", "Lumiere", "So luz"},
    {"Silent", "Silencio", "Silence", "Silencio"},
};

const char* T(const char* en) {
    if(!en || ag_lang == AgLangEn) return en;
    for(size_t i = 0; i < COUNT_OF(ag_words); i++) {
        if(strcmp(ag_words[i].en, en) == 0) {
            const char* s = ag_lang == AgLangEs ? ag_words[i].es :
                            ag_lang == AgLangFr ? ag_words[i].fr :
                                                  ag_words[i].pt;
            return s ? s : en;
        }
    }
    return en;
}

const char* ag_lang_name(uint8_t lang) {
    static const char* const names[AgLangCount] = {"English", "Espanol", "Francais", "Portugues"};
    return lang < AgLangCount ? names[lang] : names[0];
}

const char* ag_region_name(uint8_t region) {
    return region == AgRegionEurope ? T("Europe/UK") : T("Americas");
}

const char* ag_alerts_name(uint8_t mode) {
    return mode == AgAlertsLight  ? T("Light only") :
           mode == AgAlertsSilent ? T("Silent") :
                                    T("Buzz+light");
}

static const char ag_help_es[] = "COMO USAR\n"
                                 "Barrido rapido (empieza):\n"
                                 "escucha 18 segundos radio\n"
                                 "Sub-GHz, lectores NFC y de\n"
                                 "125 kHz, e infrarrojo. No\n"
                                 "oye camaras: usan Wi-Fi o\n"
                                 "Bluetooth. Usa el barrido\n"
                                 "del telefono y la placa\n"
                                 "Wi-Fi.\n"
                                 "\n"
                                 "Buscar microfonos: recorre\n"
                                 "todas las bandas y lista\n"
                                 "senales que casi nunca se\n"
                                 "apagan. OK fija la mas\n"
                                 "fuerte: la barra crece al\n"
                                 "acercarte. Las antenas de\n"
                                 "celular y radio nunca dan\n"
                                 "ALERTA.\n"
                                 "\n"
                                 "Modo vigilancia: deja el\n"
                                 "Flipper en un cuarto. Lo\n"
                                 "aprende y luego avisa de\n"
                                 "cualquier senal NUEVA.\n"
                                 "\n"
                                 "Espectro: imagen en vivo\n"
                                 "de las bandas. OK borra.\n"
                                 "\n"
                                 "Revisar el auto: apaga\n"
                                 "todos los telefonos y\n"
                                 "espera 10 minutos. Rafagas\n"
                                 "con todo apagado pueden\n"
                                 "ser un rastreador.\n"
                                 "\n"
                                 "Detectar lector NFC/125k:\n"
                                 "avisa cuando un lector se\n"
                                 "enciende cerca. Normal en\n"
                                 "cajas y puertas.\n"
                                 "\n"
                                 "Mi tarjeta NFC y Probar\n"
                                 "funda: solo lectura, nada\n"
                                 "se copia ni se guarda.\n"
                                 "\n"
                                 "Wi-Fi, BT y camara: necesita\n"
                                 "una placa ESP32 con\n"
                                 "Marauder en el GPIO.\n"
                                 "\n"
                                 "Ajustes e idioma: idioma,\n"
                                 "region (bandas de America\n"
                                 "o Europa) y alertas\n"
                                 "(vibra, solo luz o\n"
                                 "silencio).\n"
                                 "\n"
                                 "Todo se guarda con fecha y\n"
                                 "hora en la SD:\n"
                                 "apps_data/acres_guardian/\n"
                                 "findings.log\n"
                                 "\n"
                                 "LIMITES\n"
                                 "Solo escucha: nunca\n"
                                 "bloquea ni ataca. Una\n"
                                 "deteccion es una pista, no\n"
                                 "una prueba. Usala en tu\n"
                                 "entorno y tus equipos, y\n"
                                 "sigue las leyes locales.\n";

static const char ag_help_fr[] = "MODE D'EMPLOI\n"
                                 "Balayage rapide (debut):\n"
                                 "ecoute 18 secondes la radio\n"
                                 "Sub-GHz, les lecteurs NFC\n"
                                 "et 125 kHz, et l'infrarouge.\n"
                                 "Il n'entend pas les\n"
                                 "cameras: elles utilisent\n"
                                 "le Wi-Fi ou le Bluetooth.\n"
                                 "Utilisez le telephone et la\n"
                                 "carte Wi-Fi.\n"
                                 "\n"
                                 "Micros espions: parcourt\n"
                                 "toutes les bandes et liste\n"
                                 "les signaux presque\n"
                                 "permanents. OK suit le plus\n"
                                 "fort: la barre monte quand\n"
                                 "vous approchez. Les\n"
                                 "antennes relais ne donnent\n"
                                 "jamais d'ALERTE.\n"
                                 "\n"
                                 "Mode sentinelle: laissez le\n"
                                 "Flipper dans une piece. Il\n"
                                 "l'apprend puis signale tout\n"
                                 "NOUVEAU signal.\n"
                                 "\n"
                                 "Spectre: image en direct\n"
                                 "des bandes. OK efface.\n"
                                 "\n"
                                 "Verifier la voiture:\n"
                                 "eteignez tous les\n"
                                 "telephones et attendez 10\n"
                                 "minutes. Des rafales avec\n"
                                 "tout eteint peuvent etre\n"
                                 "un traceur.\n"
                                 "\n"
                                 "Detecter lecteur NFC/125k:\n"
                                 "alerte quand un lecteur\n"
                                 "s'allume pres de vous.\n"
                                 "Normal aux caisses.\n"
                                 "\n"
                                 "Ma carte NFC et Tester\n"
                                 "l'etui: lecture seule, rien\n"
                                 "n'est copie ni garde.\n"
                                 "\n"
                                 "Wi-Fi, BT et camera: carte\n"
                                 "ESP32 avec Marauder sur le\n"
                                 "GPIO.\n"
                                 "\n"
                                 "Reglages et langue: langue,\n"
                                 "region (bandes Ameriques\n"
                                 "ou Europe) et alertes\n"
                                 "(vibre, lumiere ou\n"
                                 "silence).\n"
                                 "\n"
                                 "Tout est garde avec date\n"
                                 "et heure sur la carte SD:\n"
                                 "apps_data/acres_guardian/\n"
                                 "findings.log\n"
                                 "\n"
                                 "LIMITES\n"
                                 "Ecoute seulement: ne\n"
                                 "brouille et n'attaque\n"
                                 "jamais. Une detection est\n"
                                 "un indice, pas une preuve.\n"
                                 "Pour votre entourage et\n"
                                 "votre materiel, selon les\n"
                                 "lois locales.\n";

static const char ag_help_pt[] = "COMO USAR\n"
                                 "Varredura rapida (inicio):\n"
                                 "ouve 18 segundos radio\n"
                                 "Sub-GHz, leitores NFC e\n"
                                 "125 kHz, e infravermelho.\n"
                                 "Nao ouve cameras: elas\n"
                                 "usam Wi-Fi ou Bluetooth.\n"
                                 "Use o celular e a placa\n"
                                 "Wi-Fi.\n"
                                 "\n"
                                 "Procurar escutas: percorre\n"
                                 "todas as faixas e lista\n"
                                 "sinais quase sempre\n"
                                 "ligados. OK segue o mais\n"
                                 "forte: a barra sobe quando\n"
                                 "voce chega perto. Torres de\n"
                                 "celular nunca dao ALERTA.\n"
                                 "\n"
                                 "Modo sentinela: deixe o\n"
                                 "Flipper num comodo. Ele\n"
                                 "aprende e depois avisa de\n"
                                 "qualquer sinal NOVO.\n"
                                 "\n"
                                 "Espectro: imagem ao vivo\n"
                                 "das faixas. OK zera.\n"
                                 "\n"
                                 "Verificar o carro: desligue\n"
                                 "todos os celulares e\n"
                                 "espere 10 minutos. Rajadas\n"
                                 "com tudo desligado podem\n"
                                 "ser um rastreador.\n"
                                 "\n"
                                 "Detectar leitor NFC/125k:\n"
                                 "avisa quando um leitor\n"
                                 "liga perto. Normal em\n"
                                 "caixas e portas.\n"
                                 "\n"
                                 "Meu cartao e Testar capa:\n"
                                 "so leitura, nada e copiado\n"
                                 "nem salvo.\n"
                                 "\n"
                                 "Wi-Fi, BT e camera: placa\n"
                                 "ESP32 com Marauder no\n"
                                 "GPIO.\n"
                                 "\n"
                                 "Ajustes e idioma: idioma,\n"
                                 "regiao (faixas das Americas\n"
                                 "ou Europa) e alertas\n"
                                 "(vibra, so luz ou\n"
                                 "silencio).\n"
                                 "\n"
                                 "Tudo fica salvo com data e\n"
                                 "hora no cartao SD:\n"
                                 "apps_data/acres_guardian/\n"
                                 "findings.log\n"
                                 "\n"
                                 "LIMITES\n"
                                 "So escuta: nunca bloqueia\n"
                                 "nem ataca. Uma deteccao e\n"
                                 "uma pista, nao uma prova.\n"
                                 "Use no seu ambiente e nos\n"
                                 "seus aparelhos, seguindo as\n"
                                 "leis locais.\n";

const char* ag_help_text_lang(void) {
    switch(ag_lang) {
    case AgLangEs:
        return ag_help_es;
    case AgLangFr:
        return ag_help_fr;
    case AgLangPt:
        return ag_help_pt;
    default:
        return NULL; // use the full English help
    }
}

const char* ag_about_extra_lang(void) {
    switch(ag_lang) {
    case AgLangEs:
        return "\nUna app gratuita y\naltruista para que la gente\nse proteja. Solo escucha:\nnunca bloquea ni ataca.\n";
    case AgLangFr:
        return "\nUne app gratuite et\naltruiste pour aider chacun\na se proteger. Ecoute\nseulement: n'attaque jamais.\n";
    case AgLangPt:
        return "\nUm app gratuito e\naltruista para as pessoas\nse protegerem. So escuta:\nnunca bloqueia nem ataca.\n";
    default:
        return "";
    }
}

void ag_settings_load(Storage* storage) {
    File* file = storage_file_alloc(storage);
    char buf[96] = {0};
    if(storage_file_open(file, AG_SETTINGS_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        size_t n = storage_file_read(file, buf, sizeof(buf) - 1);
        buf[n] = 0;
        const char* p;
        if((p = strstr(buf, "lang=")) != NULL) ag_lang = (uint8_t)atoi(p + 5) % AgLangCount;
        if((p = strstr(buf, "region=")) != NULL) ag_region = (uint8_t)atoi(p + 7) % AgRegionCount;
        if((p = strstr(buf, "alerts=")) != NULL)
            ag_alerts_mode = (uint8_t)atoi(p + 7) % AgAlertsCount;
    }
    storage_file_close(file);
    storage_file_free(file);
    ag_region_apply();
}

void ag_settings_save(Storage* storage) {
    char buf[64];
    int n = snprintf(
        buf, sizeof(buf), "lang=%u\nregion=%u\nalerts=%u\n", ag_lang, ag_region, ag_alerts_mode);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, AG_SETTINGS_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(file, buf, (size_t)n);
    }
    storage_file_close(file);
    storage_file_free(file);
}

// The bands the Sub-GHz monitor watches. Both lists are receive-only.
static const uint32_t ag_freqs_americas[AG_SUB_FREQS] = {
    300000000,
    303875000,
    310000000,
    315000000,
    318000000,
    390000000,
    418000000,
    433920000,
    434420000,
    868350000,
    915000000,
    925000000,
};
static const uint32_t ag_freqs_europe[AG_SUB_FREQS] = {
    315000000,
    390000000,
    433075000,
    433420000,
    433920000,
    434420000,
    434775000,
    446000000,
    868000000,
    868350000,
    868950000,
    869850000,
};

uint32_t ag_sub_freqs[AG_SUB_FREQS];

void ag_region_apply(void) {
    memcpy(
        ag_sub_freqs,
        ag_region == AgRegionEurope ? ag_freqs_europe : ag_freqs_americas,
        sizeof(ag_sub_freqs));
}
