# Age of Empires I · DS Homebrew

[English guide](docs/ENGLISH.md) · [Commandes et progression](docs/JOUER.md) · [Tests et développement](docs/TESTS.md) · [L’autre jeu](https://github.com/vp-fraps/aoe2-ds-homebrew)

Un jeu de stratégie en temps réel pour Nintendo DS et DS Lite, inspiré d’**Age of Empires Gold Edition**. Développez votre village, formez une armée et affrontez l’ordinateur ou un autre joueur en duel local.

| Choisir une partie | Village à l’âge du bronze | Attaquer le forum rouge |
|:---:|:---:|:---:|
| ![Menu de bataille, de village libre et de conquête sous les pyramides au coucher du soleil](docs/captures/menu.png) | ![Mini-carte et ressources en haut, cinq soldats sélectionnés dans le village en bas](docs/captures/village.png) | ![Sept soldats bleus à l’assaut du village rouge près du pont](docs/captures/assaut.png) |

*Ces captures de melonDS montrent les graphismes de démonstration du projet. L’import de votre CD ajoute les graphismes et les voix du jeu d’origine.*

<details>
<summary><strong>Voir les commandes au stylet et la carte du monde</strong></summary>

| Construire avec **L** | Former avec **A** | Maintenir **Y** pour la carte |
|:---:|:---:|:---:|
| ![Menu tactile des bâtiments et de leurs coûts, dont le grenier et le puits de stockage](docs/captures/construction.png) | ![Forum sélectionné avec deux villageois en attente de formation](docs/captures/formation.png) | ![Carte du monde avec les deux camps de part et d’autre de la rivière](docs/captures/carte.png) |

Touchez une unité pour la sélectionner. Maintenez **L** et touchez une cible pour donner un ordre. Sur la grande carte, ce même geste permet d’envoyer un groupe au loin sans déplacer la caméra.

</details>

<details>
<summary><strong>Voir la fenêtre de jeu sur Windows</strong></summary>

Le lanceur exécute la même ROM dans melonDS. Les boutons à droite changent selon la sélection. Ici, le forum forme un villageois. Un clic droit sur un arbre enverra la recrue y couper du bois dès sa sortie.

![Fenêtre Windows avec les deux écrans de la DS à gauche et les commandes du forum à droite](docs/captures/windows.png)

</details>

**Il faut fournir sa propre copie de l’édition française compatible.** Ce dépôt ne contient aucun jeu commercial, média extrait, installateur d’origine, lien de téléchargement du jeu ou ROM compilée. La conversion s’effectue localement et ne lance aucun exécutable du CD.

## Préparer le jeu sous Windows

L’importateur reconnaît le CD français **Age of Empires Gold Edition**. Il accepte l’image brute `Aoe1.bin` de 672 989 520 octets ou un ZIP contenant cette image. L’empreinte du BIN est vérifiée avant conversion. Cette adaptation utilise les données du jeu de base.

1. Télécharger le code avec **Code → Download ZIP** sur GitHub puis le décompresser, ou cloner ce dépôt. Conserver l’image du CD et son ZIP à l’extérieur du projet.
2. Prévoir Windows x64, Python 3.12 ou plus récent avec Tk et Docker Desktop démarré en mode conteneurs Linux. Python 3.13 a servi aux essais. Installer FFmpeg dans le PATH pour inclure la vidéo d’ouverture.
3. Double-cliquer sur **Installer.cmd** et choisir son fichier. On peut aussi déposer le fichier sur ce raccourci. L’assistant crée un environnement Python dans `.venv`, compile la ROM avec BlocksDS, importe les données dans le profil Windows et prépare l’émulateur.
4. Ouvrir **Jouer sur PC.cmd** ou **Jouer sans intro.cmd**. Pour une première partie tranquille, appuyer sur **X**. Pour une bataille avancée, appuyer sur **L** au menu.

L’installation initiale a besoin d’Internet pour les outils de développement et d’émulation. Les fichiers du jeu sont lus sur le PC. Sans FFmpeg, l’assistant prépare une version sans vidéo. Après une installation réussie, **Importer le jeu.cmd** permet de refaire uniquement l’import.

## Jouer sur DS Lite

Si la carte contient déjà une version du projet, sauvegarder d’abord ses fichiers BIN et SAV sur le PC. Dans la barre d’adresse de l’Explorateur, saisir `%LOCALAPPDATA%\AoE1DS\DS-Lite`. Copier **le contenu** de ce dossier à la racine d’une microSD compatible avec son lanceur homebrew.

```text
Homebrew/AoE1DS.nds
RIVES3.BIN
RIVESMAP.BIN
RIVESUI.BIN
RIVESVOX.BIN
RIVESFX.BIN
RIVESFMV.BIN
```

Le dernier fichier contient la vidéo facultative. Les deux projets utilisent des noms de fichiers distincts et peuvent cohabiter sur la même carte. Éjecter la carte, l’insérer dans le linker et lancer **AoE1DS.nds** dans Homebrew. Le chargement et les sauvegardes demandent un accès DLDI à la carte. Si les graphismes de démonstration apparaissent, vérifier la racine de la carte, la version du CD et le support DLDI.

## Jouer à deux

Chaque joueur doit utiliser la même version du même projet et sa propre copie du jeu. Au menu principal de chaque DS, appuyer sur **B**. Sur la première choisir **A · Créer**, puis sur la seconde **X · Rejoindre**. La partie démarre sur la carte Rivières, à l’âge du bronze. Chaque joueur voit ses unités en bleu. Maintenir START pour quitter.

Sur PC, **Duel sur PC.cmd** ouvre deux fenêtres reliées localement. Cliquer sur une fenêtre pour lui donner le clavier. Ce mode permet de tester les deux camps sur un seul ordinateur.

## Ce qui fonctionne et ce qui reste à faire

- Village libre, bataille, conquête, départ avancé et duel local expérimental.
- Trois familles de cartes générées en 64 × 64, brouillard de guerre, scénarios fixes en 48 × 48, 50 unités par camp.
- Quatre âges de la pierre au fer, guerriers, archers, cavalier lourd, hoplites et phalanges.
- Formation en file, points de ralliement, réparations, recherche et deux sauvegardes alternées.
- Les campagnes historiques, la navigation et l’arbre de technologies complet ne sont pas inclus. Les règles et les durées ont été adaptées à la DS.

La version publiée a été testée dans melonDS. La fluidité, la lecture depuis le linker et la liaison sans fil sur deux consoles physiques restent à confirmer.

## Reprendre le projet

Le moteur est écrit en C avec BlocksDS. Le [guide de développement](docs/TESTS.md) explique comment le compiler et le tester sans CD.

Le code est disponible sous [GNU GPL version 3](LICENSE), identifiant `GPL-3.0-only`. Ce projet indépendant n’est pas affilié aux éditeurs du jeu. La licence du dépôt couvre son code et ses créations originales. Les fichiers commerciaux et les données extraites restent exclus.

Les contributions sont bienvenues. Pour signaler un problème, indiquer le matériel ou l’émulateur, le numéro de carte, le mode de jeu et les étapes pour reproduire le problème. Garder les fichiers du CD, les sauvegardes, les captures réalisées avec les données du CD et les fichiers convertis sur son propre appareil.
