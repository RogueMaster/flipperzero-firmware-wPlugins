# Suivi Colis — Flipper Zero

> 🇫🇷 **Français** | 🇬🇧 [English version](README.en.md)

Suivi de colis en temps réel sur **Flipper Zero + WiFi Devboard** (UPS, Colissimo, Chronopost, Mondial Relay, DHL, FedEx, Cainiao…). **100 % autonome, sans PC.**

| Résumé (5 étapes) | Historique |
| :---: | :---: |
| ![Résumé](docs/preview_summary.png) | ![Historique](docs/preview_history.png) |

## Ce que ça fait

* Suivi multi-transporteurs en direct (jusqu'à **10 colis**, ajout / renommage / suppression).
* **Timeline 5 étapes** + livraison estimée + historique des dernières étapes.
* **FR / EN** intégré (`Opt▶ → Langue: FR / EN`, français par défaut).
* Auto-MAJ toutes les **15 min** avec alerte **vibreur + LED + sonnerie** dès qu'un colis avance.

## Installation rapide

**Prérequis** : Flipper Zero (API `88.x`) + WiFi Devboard (ESP32-S2) flashé avec [FlipperHTTP v2.2.0](https://github.com/jblanked/FlipperHTTP).

1. Copie [`dist/colis_tracker.fap`](dist/colis_tracker.fap) sur ta carte SD dans `/ext/apps/GPIO/colis_tracker.fap`.
2. Lance **`Apps → GPIO → Suivi Colis`**, ouvre **`Opt▶`** pour connecter ton WiFi (2,4 GHz) et entrer ta clé API.
3. Appuie sur **`OK`** (ou **`◀Colis`**) pour ajouter ton premier numéro de suivi.

### Clé API gratuite (recommandé : Ship24)

Crée un compte gratuit sur [dashboard.ship24.com](https://dashboard.ship24.com/) (**Tracking API → Per-shipment → Free**, 10 colis/mois sans CB), puis copie ta clé `apik_...` :
* Soit dans **`Opt▶ → Saisir Cle API...`** sur le Flipper,
* Soit dans un fichier `/ext/apps_data/colis_tracker/api.cfg` sur la carte SD :
  ```text
  ship24
  apik_TA_CLE_ICI
  ```

*(Compatible aussi avec **17TRACK**, **La Poste**, **Cainiao** sans clé, ou un proxy URL perso.)*

## Contrôles

* **`OK`** : rafraîchir *(appui long : colis suivant)*
* **`Haut` / `Bas`** : ouvrir / parcourir l'historique
* **`Gauche` (`◀Colis`)** : mes colis (ajouter, renommer, modifier, supprimer)
* **`Droite` (`Opt▶`)** : langue (FR/EN), API, alertes & WiFi

## Compiler soi-même

```powershell
ufbt           # compile dist/colis_tracker.fap
ufbt launch    # installe et lance sur le Flipper Zero
```
