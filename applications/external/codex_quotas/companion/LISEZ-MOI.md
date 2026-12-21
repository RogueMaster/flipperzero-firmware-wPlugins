# Codex Quotas 1.5 pour Flipper Zero

Application pour le firmware **officiel 1.5.1** ou **Momentum mntm-012**, avec un relais USB pour Linux et un [mode Wi-Fi auto-hébergé](WIFI.md). Elle affiche la part restante des quotas généraux partagés entre **ChatGPT et Codex** sur **5 heures** et **7 jours**. Le relais interroge Codex CLI toutes les 30 secondes. Il transmet uniquement les deux pourcentages utilisés et les délais de réinitialisation. Le texte en mode Instant ne consomme pas le quota partagé. Selon le forfait, le créneau 5 h peut être absent ; l’écran indique alors `--`. [Règles officielles](https://help.openai.com/fr-fr/articles/20001733-bringing-chat-and-work-together-in-chatgpt).

Si le relais est déjà installé, tu peux conserver ton dossier et ton environnement Python. Remplace le fichier `codex_quotas.fap` sur le Flipper. Tu peux également remplacer `relais.py` sur ton PC pour que le terminal affiche les deux valeurs.

## Installation sur le Flipper

1. Décompresse le ZIP sur ton PC. Avec qFlipper, branche ton Flipper avec un câble USB capable de transférer des données.
2. Dans **File Manager → SD Card → apps → Tools**, copie `codex_quotas.fap`. Crée le dossier `Tools` si nécessaire.
3. Ferme qFlipper et débranche le câble USB. Ouvre **Apps → Tools → Codex Quotas** sur le Flipper, puis rebranche-le. Il expose alors un deuxième port USB.

## Mise en route du relais sur Linux Mint

Le relais utilise Python 3 et [Codex CLI](https://learn.chatgpt.com/docs/codex/cli). Si `codex --version` fonctionne déjà dans ton terminal, tu peux réutiliser cette installation. Sinon, installe Codex CLI depuis le guide officiel. Vérifie ensuite la session avec `codex login status`, ou lance `codex login` et connecte-toi avec le compte ChatGPT que tu utilises pour ChatGPT et Codex.

Dans le dossier `Codex-Quotas` extrait du ZIP, exécute une fois ces commandes.

```bash
python3 -m venv .venv
.venv/bin/python -m pip install -r requirements.txt
```

Démarre le relais chaque fois que tu veux utiliser l'écran.

```bash
.venv/bin/python relais.py
```

Le relais trouve automatiquement le port USB de l'application. Laisse le terminal ouvert. **Gauche** ou **Droite** bascule entre **Restant** et **Utilisé**. Un appui long sur **OK** passe en français. Un appui court sur **OK** affiche le délai avant réinitialisation et revient aux pourcentages. **Retour** ferme l'application. Sur le PC, **Ctrl+C** arrête le relais.

| Indication | Signification |
| --- | --- |
| Attente USB | Le Flipper essaie d'ouvrir le canal USB. Ferme qFlipper si cet état persiste |
| En direct | Mesure récente obtenue depuis Codex |
| Hors ligne | La liaison USB est coupée. Les valeurs restent visibles tant que l'application est ouverte |
| Derniere lecture | Le PC n'a plus de mesure récente ou Codex a renvoyé une erreur |
| Quotas absents ou `--` | Codex n'a pas fourni ce quota ou ce délai |
| A verifier | L'heure annoncée est passée. Le prochain relevé indiquera le nouveau délai quand Codex le fournit |

## Vérifier l'installation

- **Test de l'écran avec des valeurs fictives**. Lance `.venv/bin/python relais.py --demo`. Le Flipper affiche **Mode demo**. Ce test fonctionne sans connexion à Codex.
- **Test du compte depuis le PC**. Lance `.venv/bin/python relais.py --check`. Le relais affiche la part restante et la part utilisée des quotas généraux, même sans Flipper.
- **Port de données absent**. Avec l'application ouverte, débranche et rebranche le câble. Dans `.venv/bin/python -m serial.tools.list_ports -v`, le Flipper doit aussi présenter une interface USB qui se termine par `:1.2`.
- **Accès série refusé par Linux**. Vérifie que qFlipper est fermé et que ton utilisateur a accès au port. Sur Linux Mint, tu peux ajouter ton compte au groupe `dialout` avec `sudo usermod -aG dialout "$USER"`, puis fermer et rouvrir ta session.
- **Erreur lors de la création de l'environnement Python**. Installe `python3-venv` avec `sudo apt install python3-venv`, puis relance les commandes.
- **API incompatible**. Prends le FAP qui correspond au SDK de ton firmware. Vérifie la version du firmware dans les réglages du Flipper si le chargeur refuse le fichier.

## Sources et validation

Le dossier `source` contient le code de l'application et les tests. Le build uFBT valide la cible **f7**, API **87.1**. Les tests locaux valident le format des messages, la gestion des valeurs manquantes, le délai de réinitialisation et le parcours du relais jusqu'au parseur C via un port série virtuel. L'écran et l'USB restent à vérifier sur un Flipper physique.

[Documentation Codex App Server](https://developers.openai.com/codex/app-server) · [Momentum mntm-012](https://github.com/Next-Flip/Momentum-Firmware/releases/tag/mntm-012)
