# Codex Quotas 1.5 : Wi-Fi et serveur auto-hébergé

La **Wi-Fi Devboard officielle du Flipper Zero (ESP32-S2)** reçoit les quotas via HTTPS sur le réseau local et les transmet au Flipper par GPIO. Le relais peut tourner sur un PC Linux, un mini-PC ou une VM de ton homelab. Le même FAP garde le mode USB. Aucun serveur de l’auteur n’est nécessaire.

## 1. Préparer ton serveur Linux

Il faut Python 3 (3.9+), OpenSSL, [Codex CLI](https://learn.chatgpt.com/docs/codex/cli) et l’accès Internet. Travaille sous le compte Linux qui lancera le service, sans root. Pour tester avec de fausses valeurs, la connexion Codex n’est pas nécessaire.

- Vérifie la session avec `codex login status`. Pour un serveur sans navigateur, active la connexion par code dans les paramètres de sécurité ChatGPT (si ton compte le permet), puis lance `codex login --device-auth`.
- Attribue au serveur une adresse LAN stable (réservation DHCP par exemple) et un nom DNS, p. ex. `quota.home.arpa`. Fais résoudre ce nom par le même DNS que celui utilisé par le Wi-Fi 2,4 GHz de la Devboard. Vérifie-le depuis ton PC avec `getent ahostsv4 quota.home.arpa`.
- Ne redirige pas le port vers Internet. Autorise le TCP 8765 uniquement depuis ton réseau de confiance et n’utilise pas d’adresse d’écoute publique. Le serveur Codex reste local et n’écoute pas sur le réseau : le relais lui parle par stdin/stdout.

Décompresse les sources sous `~/codex-quotas-wifi`. Génère le certificat et le jeton une fois par serveur. Remplace le nom DNS par celui que tu vas mettre dans l’URL de la Devboard.

```bash
cd ~/codex-quotas-wifi
python3 wifi/setup_relay.py --host quota.home.arpa --output ~/.config/codex-quotas-wifi
read -rp "IPv4 LAN du serveur : " RELAY_BIND
python3 relais_wifi.py --bind "$RELAY_BIND" --config ~/.config/codex-quotas-wifi --demo
```

Le relais lit à la demande : le premier appel authentifié déclenche une mesure. Les lecteurs partagent le résultat pendant l’intervalle de rafraîchissement. Les appels au relais ne lancent ni chat ni tâche Codex. L’option `--demo` envoie uniquement des valeurs fictives, identifiées sur le Flipper.

## 2. Flasher et configurer la Devboard

1. Débranche la Devboard du Flipper et connecte-la en USB à ton PC. Pour passer en mode flash, maintiens **BOOT**, presse puis relâche **RESET**, puis relâche **BOOT**. Repère le port de la Devboard avec `ls -l /dev/serial/by-id/` ou `ls /dev/ttyACM*`.
2. Sur ton **PC Linux**, depuis le dossier extrait `codex-quotas-wifi`, installe les outils locaux et flashe le fichier fourni. Remplace `/dev/ttyACM0` par le port de la Devboard.

```bash
python3 -m venv .venv
.venv/bin/python -m pip install -r requirements.txt 'esptool>=5,<6'
.venv/bin/python -m esptool --chip esp32s2 --port /dev/ttyACM0 --before no-reset --after no-reset write-flash \
  0x1000 firmware/devboard/bootloader.bin \
  0x8000 firmware/devboard/partitions.bin \
  0xe000 firmware/devboard/boot_app0.bin \
  0x10000 firmware/devboard/firmware.bin
```

3. Presse **RESET** et vérifie le port, qui peut changer après le démarrage. Copie **seulement** `ca.crt` et `token` depuis `~/.config/codex-quotas-wifi` sur ton PC, dans un dossier privé (par exemple `~/.config/codex-quotas-board`, permissions 700). Le fichier `server.key` reste sur le serveur.
4. Configure la carte. Le nom dans l’URL doit correspondre au nom du certificat. Le script demande le SSID et le mot de passe Wi‑Fi. Tu peux fournir un serveur NTP local avec `--ntp` si nécessaire. La carte a besoin d’une heure valide pour vérifier les certificats.

```bash
.venv/bin/python wifi/configure_board.py --port /dev/ttyACM0 \
  --url https://quota.home.arpa:8765/v1/quotas \
  --ca ~/.config/codex-quotas-board/ca.crt \
  --token-file ~/.config/codex-quotas-board/token
```

Les paramètres sont conservés dans la mémoire de la Devboard. La session ChatGPT et la clé TLS privée restent sur le serveur. Garde le jeton privé : il donne accès aux quotas, pas à une session ChatGPT. En cas de perte de la carte, régénère une configuration dans un nouveau dossier et reprovisionne les cartes autorisées.

### Tester depuis le PC, sans Flipper

```bash
python3 wifi/doctor.py --url https://quota.home.arpa:8765/v1/quotas \
  --ca ~/.config/codex-quotas-board/ca.crt \
  --token-file ~/.config/codex-quotas-board/token
```

Le diagnostic distingue nom DNS, certificat, jeton et lecture Codex indisponible. Il ne révèle pas les quotas ni le jeton. Laisse la première lecture s’initialiser.

## 3. Utiliser sans câble

1. Installe `firmware/momentum/codex_quotas.fap` si tu utilises Momentum mntm-012. Pour le firmware officiel 1.5.1, utilise `firmware/official/codex_quotas.fap`.
2. Flipper éteint, branche la Devboard sur son connecteur GPIO. Allume le Flipper et ouvre **Codex Quotas**.
3. Appuie sur **Haut** pour passer de l’USB au Wi‑Fi. Compte jusqu’à une trentaine de secondes pour l’association Wi‑Fi et la synchronisation de l’heure au premier démarrage. Le mode fonctionne ensuite sans PC ni câble USB. Ton serveur doit rester disponible. Pour demander un relevé plus tôt, appuie sur **Bas** en mode Wi-Fi ; le relais peut réutiliser sa mesure récente.

Si l’écran affiche **Check relay**, la carte répond sur le port série mais ne peut pas obtenir les quotas. Vérifie le DNS, l’accès au relais, le certificat, l’heure de la carte et la connexion Codex sur le serveur. Si l’écran reste sur **Waiting for Wi-Fi** sans changement pendant 40 secondes, vérifie que le firmware de la Devboard a démarré et que la carte est correctement branchée.

## 4. Activer le service permanent

Après le test manuel, arrête le relais avec Ctrl+C. Relance d’abord sans `--demo` pour vérifier la mesure du compte. Sous le même compte Linux et après avoir saisi `RELAY_BIND` comme ci-dessus, installe le service utilisateur fourni.

```bash
mkdir -p ~/.config/systemd/user
printf 'RELAY_BIND=%s\n' "$RELAY_BIND" > ~/.config/codex-quotas-wifi/network.env
install -m 0644 wifi/codex-quotas-wifi.service ~/.config/systemd/user/
systemctl --user daemon-reload
systemctl --user enable --now codex-quotas-wifi.service
journalctl --user -u codex-quotas-wifi.service -n 30 --no-pager
```

Vérifie que le service trouve `codex` dans son PATH si le CLI a été installé à un emplacement différent. Pour lancer le service au démarrage de la VM sans connexion interactive, active le maintien du gestionnaire utilisateur avec `sudo loginctl enable-linger "$USER"` si ton compte possède cette autorisation.

## Construire les firmwares soi-même

- **Flipper** : lance `ufbt` depuis `source/flipper`, avec le SDK qui correspond à ton firmware. Copie `source/flipper/dist/codex_quotas.fap`.
- **Devboard** : lance `pio run -d wifi/board` depuis le dépôt. Sans archive précompilée, récupère les trois binaires sous `wifi/board/.pio/build/flipper-wifi-devboard/` et `boot_app0.bin` sous `~/.platformio/packages/framework-arduinoespressif32/tools/partitions/` (adapte le chemin si ton dossier PlatformIO est différent). Place-les dans `firmware/devboard/` pour utiliser la commande ci-dessus.
- Pour revenir au firmware d’origine de la Devboard, suis le [guide officiel Flipper](https://developer.flipper.net/flipperzero/doxygen/dev_board_fw_update.html).

Les fichiers d’exemple ne contiennent ni accès ChatGPT, ni jeton, ni certificat ou configuration Wi-Fi prédéfinis.

## Mise à jour sans effacer le Wi-Fi

Pour une **Devboard déjà configurée sous Codex Quotas Wi-Fi 1.4 ou 1.5**, avec le partitionnement fourni par ce projet, tu peux ne réécrire que l'application. Passe d'abord en mode flash (BOOT + RESET, puis relâcher BOOT) et vérifie le port, qui peut changer :

```bash
.venv/bin/python -m esptool --chip esp32s2 --port /dev/ttyACM0 --before no-reset --after no-reset write-flash \
  0x10000 firmware/devboard/firmware.bin
```

Ne lance pas `erase-flash` : la config Wi-Fi et relais est stockée séparément de l'application. En cas de retour depuis un autre firmware, utilise l'installation complète si le partitionnement a changé et prévois de reprovisionner la carte. Pour configurer la carte par USB, utilise le port signalé par `.venv/bin/python -m serial.tools.list_ports -v` **après** un RESET sans BOOT. Si le script affiche « No reply from the Codex Quotas Devboard firmware », il s'arrête avant l'envoi du mot de passe. Vérifie le port et que c'est bien le firmware Codex Quotas qui tourne, pas le mode flash.

Consulte le [tableau des signaux LED](README.md#get-started-over-wi-fi).
