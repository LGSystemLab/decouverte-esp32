# ESP32 Découverte

Ce projet transforme un ESP32 double cœur en point d’accès de configuration, puis en serveur Web sur le réseau local. Le tableau de bord suit les deux tâches et la mémoire de la carte. Le site tient dans le programme et fonctionne sans Internet.

## Première mise en service

La cible reprise de WaterHelioPilot est une **DOIT ESP32 DEVKIT V1 à deux cœurs et 4 Mo de flash**. Vérifier la référence de la carte avant le premier transfert. Un câble USB de données et un réseau Wi-Fi 2,4 GHz sont nécessaires.

1. Ouvrir le dossier contenant ce README et `platformio.ini` dans Visual Studio Code avec PlatformIO. Lancer les commandes depuis le terminal PlatformIO de ce dossier.
2. Compiler les deux variantes. Cette commande ne touche pas à la carte.

   ```sh
   pio run -e usb -e ota
   ```

3. À la première compilation, `scripts/prepare.py` crée le fichier privé `.local/acces.json`. Le conserver en lieu sûr. Il contient le préfixe du mot de passe du point d’accès et le secret des futures mises à jour. Il est exclu de Git, comme l’en-tête généré `include/DeviceSecrets.h`.
4. Lorsque la carte cible est identifiée, installer le programme en USB. Cette commande remplace le programme de la carte. Si plusieurs cartes sont branchées, préciser le port avec `--upload-port COM5` en adaptant son numéro.

   ```sh
   pio run -e usb -t upload
   pio device monitor -b 115200
   ```

5. Au besoin, appuyer sur **EN** pour revoir les messages de démarrage. Sur un ESP32 neuf, chercher le réseau `ESP32-Decouverte-XXXX`. Les quatre derniers caractères proviennent de l’adresse matérielle de la carte.
6. **Pour former la clé Wi-Fi du point d’accès, copier la valeur de `ap_prefix` dans `.local/acces.json`, puis ajouter les quatre caractères du réseau en majuscules, sans espace ni tiret supplémentaire.** Pour un réseau finissant par `-7A3F`, ajouter `7A3F`. Le secret `ota` est réservé aux mises à jour.
7. Depuis le téléphone ou l’ordinateur, rester connecté à ce réseau même si le système signale l’absence d’Internet. Le portail captif doit s’ouvrir. Sinon, saisir [http://192.168.4.1/](http://192.168.4.1/) dans le navigateur. Les sondes HTTPS ne peuvent pas être redirigées comme les requêtes HTTP.
8. Choisir un réseau dans les résultats ou saisir manuellement son SSID. Renseigner la clé du réseau domestique. Pour un réseau ouvert, cocher la case correspondante. Le mode DHCP est activé par défaut. Les paramètres avancés permettent de changer le nom d’hôte ou de définir une adresse IP fixe, une passerelle, un masque et les DNS.
9. Choisir **Tester et enregistrer**. Le test dure au plus 15 secondes pour la connexion. La sauvegarde attend l’association Wi-Fi et une adresse IP. En IP fixe, cela ne garantit pas que la passerelle ou le DNS soient joignables. En cas d’échec, corriger la saisie.
10. En cas de succès, relever l’adresse affichée. La carte redémarre après 12 secondes. Rejoindre le même réseau que la carte et ouvrir [http://esp32-decouverte.local/](http://esp32-decouverte.local/) ou l’adresse IP affichée sur le port série. Si le nom d’hôte a changé, utiliser le nouveau nom.

## Répartition de la mémoire flash

Les environnements USB et OTA utilisent tous deux `min_spiffs.csv`. Les deux emplacements de **1 920 Kio chacun** accueillent à tour de rôle le programme et le site intégré. LittleFS dispose de **128 Kio** pour la configuration. Le nom de partition `spiffs` est celui attendu par le pilote LittleFS de cette version d’Arduino. La mémoire vive indiquée sur le tableau de bord est indépendante de ces capacités.

Le premier transfert USB installe la table de partitions. Une mise à jour ArduinoOTA envoie uniquement le programme. Si une carte contient déjà des réglages sous une autre table de partitions, les sauvegarder avant de changer de table, car l’emplacement de LittleFS change.

## Ce qui se passe sur la carte

| Situation | Comportement observable |
| --- | --- |
| Partition LittleFS entièrement vierge | Après un échec du montage, chaque octet est contrôlé. Seule une zone entièrement à `0xFF` est initialisée. |
| Partition non vierge impossible à monter | Aucune remise à zéro automatique. Le formulaire signale l’erreur et désactive la sauvegarde. Examiner la carte avant toute intervention. |
| Fichier `/wifi.json` absent, vide ou invalide | Démarrage en mode `WIFI_AP` avec portail DNS et HTTP. |
| Scan | Passage temporaire en `WIFI_AP_STA`. Recherche asynchrone, suppression des doublons, affichage de 16 SSID au maximum, libération des résultats radio. |
| Nouvelle configuration | Validation, essai en gardant le point d’accès, écriture de `/wifi.tmp`, relecture et comparaison de tous les champs, puis renommage vers `/wifi.json`. |
| Perte du réseau en fonctionnement | Nouvel essai après 2 s. Si la connexion échoue, ouverture du portail et nouvelles tentatives espacées de 5, 10, 20, 40 puis 60 s au maximum entre les essais. Un client connecté au portail dispose d’un délai pour saisir ses paramètres. |
| Réseau retrouvé | Arrêt du portail, retour en `WIFI_STA`, réactivation du tableau de bord et d’ArduinoOTA. |

Le Wi-Fi de la carte peut changer de canal pendant un essai. Si le téléphone se déconnecte, rejoindre à nouveau le point d’accès ou consulter le moniteur série. Le scan et la modification des identifiants sont réservés au point d’accès. Pour changer de réseau lorsque la carte est déjà connectée, rendre l’ancien réseau indisponible le temps d’accéder au portail.

## Lire le tableau de bord

- **Cœur 0** — `WebTask` s’occupe du réseau, du DNS, de la configuration, des requêtes HTTP et des mises à jour. Les tâches système de FreeRTOS restent actives.
- **Cœur 1** — `MainTask` publie un compteur chaque seconde dans une file FreeRTOS à une place. Le serveur lit le dernier relevé sans bloquer la tâche.
- **Mémoire vive** — la jauge suit le tas utilisé. Le minimum libre indique la plus faible réserve depuis le démarrage. Le plus grand bloc est la taille maximale d’une allocation contiguë disponible.
- **Pile** — chaque tâche indique la plus petite marge observée depuis son démarrage. Une valeur proche de zéro appelle une vérification de la taille de pile et des variables locales.
- **LittleFS** — l’occupation de la partition est relevée toutes les 30 secondes. Le navigateur interroge le serveur toutes les 2 secondes. Les valeurs sont exprimées en Kio, soit 1 024 octets par Kio.

## Mettre à jour le programme et le site par Wi-Fi

Après une première installation USB, connecter le PC et la carte au même réseau local de confiance. Vérifier que la carte correspond bien au nom ou à l’adresse de destination. Pour mettre à jour le programme et les trois fichiers Web ensemble, utiliser la cible suivante.

```sh
pio run -e ota -t upload
```

Si le réseau ne résout pas les noms `.local`, ajouter `--upload-port` suivi de l’adresse IP de la carte. Après un changement de nom d’hôte, adapter également la destination.

Le script `scripts/ota.py` utilise le secret local sans l’ajouter à la ligne de commande. Pour gérer ce secret séparément, la variable `ESP32_OTA_PASSWORD` peut le remplacer (16 à 63 caractères ASCII imprimables sans espace). Utiliser la même valeur pour la première compilation USB et les envois OTA. Changer la clé avant un envoi ne permet pas de s’authentifier avec l’ancienne. Si le secret d’origine est perdu, réinstaller en USB.

**Ne pas utiliser `uploadfs` pour changer le site.** Le HTML, le CSS et le JavaScript sont intégrés au programme lors de la compilation. Réécrire la partition LittleFS pourrait effacer les réglages. La mise à jour normale utilise l’autre partition applicative.

Le serveur HTTP et ArduinoOTA sont destinés à un réseau local de confiance. Le mot de passe du réseau est conservé dans LittleFS sans chiffrement applicatif. Le tableau de bord est en lecture seule sur le réseau local. Les API ne renvoient jamais la clé Wi-Fi. Ne pas publier `.local/`, l’en-tête généré, une copie de la flash ou les binaires personnalisés.

## Où lire le code

| Chemin | Rôle |
| --- | --- |
| `src/main.cpp` | Lancement des tâches et échange du dernier relevé |
| `lib/models/` | Configuration, mesures et règles de validation réseau |
| `lib/services/system/ConfigService.cpp` | Montage de LittleFS et stockage JSON avec ArduinoJson 7 |
| `lib/services/network/WifiService.cpp` | États de connexion, recherche des réseaux, portail captif et reconnexion |
| `lib/services/web/WebServerService.cpp` | Routes des pages et des API |
| `lib/services/system/OtaService.cpp` | Authentification et traitement des mises à jour |
| `web/` | Page Web autonome en français, sans service externe |

Par rapport à WaterHelioPilot, la configuration ne contient que les paramètres réseau. L’attente bloquante est remplacée par des changements d’état pilotés par le temps. Les dépendances de mesure, de chauffage et de débogage WebSocket sont écartées.

## Contrôles sur PC, sans carte

- Compiler les deux environnements avec `pio run -e usb -e ota`.
- Exécuter `python test/artifacts.py` après compilation pour vérifier les partitions, la taille et le contenu du site intégré, l’empreinte OTA et la préparation simulée de l’envoi.
- Avec un compilateur C++11 local, compiler et exécuter `test/network_rules.cpp`. Par exemple, lancer `g++ -std=c++11 test/network_rules.cpp -o .pio/rules.exe`, puis `.\.pio\rules.exe` sous Windows.
- Avec Node.js, Playwright et Chromium installés, lancer `node test/portal.cjs`. La variable `ESP_BROWSER` peut indiquer le chemin d’Edge. Le test intercepte toutes les requêtes et emploie des valeurs fictives. Définir `ESP_PREVIEW=1` pour produire des captures dans `.pio/`.

## Recette sur une carte d’essai

- [ ] Confirmer dans le moniteur série que WebTask fonctionne sur le cœur 0 et MainTask sur le cœur 1.
- [ ] Tester sur une partition de test les cas absent, vide et JSON invalide, puis confirmer l’absence de formatage automatique d’une partition non vierge illisible.
- [ ] Tester le portail sur téléphone, l’accès manuel, le scan, un réseau masqué et une mauvaise clé, puis une saisie correcte.
- [ ] Redémarrer sans nouvelle saisie, vérifier DHCP et les paramètres IP fixes sur un réseau adapté.
- [ ] Interrompre le Wi-Fi, attendre le portail, restaurer le réseau et observer la reconnexion, puis le retour du service OTA.
- [ ] Vérifier que la lecture de `/wifi.json` et de `/wifi.tmp` est refusée et qu’aucun secret ne figure dans les journaux ou les réponses.
- [ ] Répéter les scans et les chargements de page. Vérifier que le compteur continue, que la mémoire se stabilise et que les deux tâches gardent une marge de pile suffisante.
- [ ] Modifier un texte de l’interface et la version du programme, transférer en OTA puis vérifier le changement et la conservation des identifiants.
