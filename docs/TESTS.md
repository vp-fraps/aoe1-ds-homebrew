# Développer et tester AoE1DS

[Accueil](../README.md) · [Commandes](JOUER.md)

## Structure

- `source/main.c` gère les deux écrans, les gestes au stylet, les boutons et les menus.
- `source/maps.c`, `sim.c`, `realm.c`, `village.c` et `war.c` font tourner la carte, les déplacements, l’économie et le combat.
- `source/radio.c` échange les commandes des deux joueurs. `duel.c` adapte le même monde au point de vue de chaque camp.
- `source/save.c` gère les deux emplacements de sauvegarde. `carte_ds.py` prépare une carte virtuelle pour les tests Windows.
- `tools/art.py` crée les graphismes de démonstration utilisés pour le développement. Le script de compilation n’utilise aucune donnée du CD.
- `tools/disc.py` vérifie la copie du joueur. `importer_jeu.py` appelle les convertisseurs du dossier `tools` pour préparer les fichiers externes.

## Parcours rapide sous Windows

Lancer les commandes depuis la racine du dépôt dans PowerShell. Les prérequis sont détaillés dans le [guide d’installation](../README.md). La première commande valide la copie sans installer d’outil. La seconde prépare l’ensemble. Adapter le chemin à son fichier personnel.

```powershell
python -B installer.py --verifier "D:\Jeux\mon-cd.zip"
python -B installer.py "D:\Jeux\mon-cd.zip"
```

Ajouter `--ds` pour omettre l’émulateur ou `--sans-intro` pour ignorer le film. La conversion conserve une ancienne vidéo si elle existe. Pour la désactiver sur console, mettre `RIVESFMV.BIN` de côté avant de copier les données.

## Compiler et tester sans média commercial

Un développeur peut tester le moteur seul. Sous Linux, avec GCC et les bibliothèques de détection des erreurs mémoire, lancer ces commandes depuis la racine du projet. Sous Windows avec WSL, les faire précéder de `wsl.exe --`.

```sh
sh tests/engine.sh --quick
sh tests/engine.sh
sh tests/cartes.sh
```

Le test complet inclut les vérifications rapides. Il examine les dépôts des ressources, les files, les combats, les sauvegardes, les départs de l’IA et les duels. Les contrôles de génération parcourent les numéros 1 à 9 999 de chacune des trois familles de cartes. Les deux scripts activent AddressSanitizer et UndefinedBehaviorSanitizer.

Pour créer la ROM de développement et les outils d’émulation sous Windows, exécuter les quatre premières commandes ci-dessous si l’assistant n’a pas déjà préparé le projet. Docker Desktop doit être actif. La version de BlocksDS est fixée dans `compiler.py`. Le script `preparer_tests.py` vérifie l’empreinte du paquet melonDS DS 1.4.0 et installe libretro.py dans `.local`.

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
.\.venv\Scripts\python.exe -B compiler.py
.\.venv\Scripts\python.exe -B preparer_tests.py

$py = ".\.venv\Scripts\python.exe"
& $py -B test_commandes.py --cycles 3
& $py -B test_cartes.py
& $py -B test_ds.py
& $py -B test_ds.py --battle
& $py -B test_ds.py --save
```

## Essais avec sa propre copie

Pour refaire l’import après compilation, exécuter la commande `importer_jeu.py` ci-dessous. FFmpeg est requis pour les essais de l’introduction. Les scripts écrivent leurs résultats dans `results`. Les fichiers convertis restent dans `%LOCALAPPDATA%\AoE1DS`.

```powershell
$py = ".\.venv\Scripts\python.exe"
& $py -B importer_jeu.py "D:\Jeux\mon-cd.zip"
& $py -B test_commandes.py --cycles 10 --fenetre --local
& $py -B test_cartes.py --local
& $py -B test_ds.py --local
& $py -B test_ds.py --local --battle
& $py -B test_ds.py --local --save
& $py -B test_cinema.py
& $py -B test_accueil.py
& $py -B test_radio.py
& $py -B duel_pc.py --test
```

Le test radio relie deux instances de la ROM normale par le mécanisme réseau de l’émulateur. Pour simuler des pertes de paquets et des doublons, compiler aussi une ROM instrumentée. Ce second binaire sert uniquement aux tests.

```powershell
& $py -B compiler.py --test-link
& $py -B test_duel.py
& $py -B test_duel.py --host-attacks
```

## Résultats de la première publication

| Vérification | Résultat dans l’environnement de développement |
|---|---|
| Génération | 29 997 cartes, 384 traversées complètes |
| Commandes | 373 contrôles en dix cycles, déplacement de 24 et 96 pixels sur une même durée |
| Charge | 100 soldats, 30 images/s simulées pendant la mesure |
| Film | 2 752 images décodées, fin et passage de la vidéo vérifiés |
| Duel | Accord des deux émulateurs sur le vainqueur, essais avec pertes dans les deux sens |

La vitesse simulée ne mesure pas la cadence réelle d’une DS Lite. Pour valider le matériel, essayer sur deux consoles équipées du même binaire. Vérifier le son, la fin de la vidéo et la sauvegarde après redémarrage en solo. En duel, alterner création et connexion, tester les ordres rapides des deux joueurs, la fin de partie et la sortie par START. En cas d’écart, relever la révision Git, les modèles de linkers et les actions qui précèdent le problème.

## Avant de proposer une modification

Consulter `git diff --cached --stat`. Conserver hors du dépôt les médias, les ROM, les fichiers extraits, les sauvegardes, les rapports locaux et les captures réalisées avec les données du CD. Les images de `docs/captures` montrent uniquement la version de démonstration, lancée sans données importées ni sauvegarde personnelle. Pour une nouvelle commande ou une correction de gameplay, ajouter un essai reproductible au script correspondant.
