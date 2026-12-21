# Codex Quotas 1.5

La 1.5 reprend la base USB 1.4 et le prototype Wi-Fi 1.4. La PR des visuels 1.4 est indépendante de cette mise à jour.

## Nouveautés

- **ChatGPT+Codex** remplace « Codex / Work ». Les compteurs 5 h et semaine restent séparés. Une fenêtre absente est affichée `--` au lieu d'inventer une valeur à 0 %. Ce compteur concerne le quota partagé, pas les chats texte en Instant.
- **Wi-Fi auto-hébergé** : utilise la Devboard officielle ESP32-S2 et un relais sur ta propre machine Linux ou VM. Plus besoin d'un câble vers le PC quand tout est configuré. Le mode USB reste proposé sur le même FAP.
- **Relais plus sobre** : il ne lance Codex App Server qu'à la demande d'un client authentifié et relâche le processus au bout d'environ 90 secondes d'inactivité. Un cache sert plusieurs afficheurs. L'intervalle nominal USB et Wi-Fi passe de 15 à 30 secondes (en régime stable, environ 120 lectures/heure au lieu de 240 pour un client, hors tentatives de reprise). Le délai affiché continue de décroître entre deux lectures.
- **Reprise et affichage** : en Wi-Fi, nouvelle tentative de connexion à 5 s au lieu de 15 s quand il manque une lecture récente ou en cas d'erreur ; veille radio activée ; moins de réveils périodiques et pas de redessin périodique si l'écran ne change pas. Si la liaison coupe, la dernière lecture reste affichée et son âge est indiqué. **Bas** demande un relevé Wi-Fi plus tôt, sans forcer une vraie requête si la mesure en cache est récente.
- **Diagnostic** : `wifi/doctor.py` vérifie DNS, certificat HTTPS, jeton et disponibilité de la mesure. L'accès est limité au relais HTTPS authentifié ; le jeton du relais n'est pas un jeton de compte ChatGPT.

- **LED de la Devboard** : bleu au démarrage, cyan à la connexion Wi-Fi, bref vert après un relevé, rouge pour le Wi-Fi et orange pour les problèmes de relais ou d'horloge. Elle reste éteinte le reste du temps.

## Bien démarrer

- `LISEZ-MOI.md` : USB.
- `WIFI.md` / `WIFI-EN.md` : Wi-Fi, lancement démo, service au démarrage, diagnostic, flash et retour au firmware de développement.
- Une installation Wi-Fi 1.4 existante peut conserver le nom DNS, les certificats, le jeton et la configuration en mémoire sur la Devboard. Fais une sauvegarde et vérifie d'abord le FAP et le relais. Ne reflashe pas une carte qui te sert à autre chose sans avoir son firmware d'origine à portée de main.
- Pour un premier essai, lance `--demo`, sélectionne Wi-Fi avec **Haut** et contrôle les barres, le compte à rebours et le statut après l'arrêt du relais. Relance le relais, réessaie Bas, puis enlève `--demo` pour faire le test avec ton compte.

## Validation et limites

Tests automatisés avec un App Server simulé, un vrai serveur TLS local et un port USB virtuel. Rendus orange réalisés avec le code de l'écran et des valeurs fictives, pas sur un appareil. Le Wi-Fi et le firmware LED ont été essayés sur le Flipper et la Devboard de l'auteur. Le gain de batterie n'a pas été mesuré.
