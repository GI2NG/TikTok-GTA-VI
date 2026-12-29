# TikTok sur le téléphone de GTA VI

Un mod pour [Tequila](https://github.com/recompdev/tequila) (mode Native) qui met TikTok sur le téléphone du jeu : la vraie page de TikTok, avec ton compte, affichée sur l'écran 3D du téléphone et commandée à la manette.

Un seul fichier à installer : [`mods/TikTok.asi`](mods/TikTok.asi).

> Projet de fan, sans lien avec TikTok, Rockstar Games, Tequila ou VISE.

## Ce qu'il fait

- **Accueil** : le fil « Pour toi », avec le créateur, la description, les J'aime, commentaires, favoris et partages.
- **Amis, Messages, Profil** : on passe d'un onglet à l'autre avec L1 et R1. En revenant sur Accueil, la vidéo est là où tu l'avais laissée.
- **Messages en lecture seule** : rien ne peut y être écrit, envoyé ni aimé. Ouvrir une conversation peut la marquer comme lue, comme sur TikTok.
- **Commandes dans le HUD** : elles remplacent celles du jeu en bas à droite tant que TikTok est ouvert, avec les boutons de ta manette (PlayStation ou Xbox). Le jeu ne reçoit pas ces boutons pendant ce temps.

## Installer

Il faut Tequila 0.8.1 en mode Native, WebView2 (déjà présent dans Windows 11) et VISE pour l'icône du téléphone. Sans VISE, TikTok s'ouvre avec F7.

1. Ferme le jeu.
2. Mets [`TikTok.asi`](mods/TikTok.asi) dans le dossier `native\mods` de Tequila.
3. Lance le jeu en mode Native, sors le téléphone et choisis l'icône TikTok.

Pour te connecter ou chercher une vidéo, F11 ouvre TikTok dans une vraie fenêtre. F11 encore, et le téléphone reprend.

Configuration testée : Tequila 0.8.1 (Native), VISE 1.1.0, jeu 1.0.2.1, manette PlayStation, 2560 x 1440.

## Commandes

| Action | PlayStation | Xbox | Clavier |
| --- | --- | --- | --- |
| Vidéo suivante, précédente | Croix bas, haut | Croix bas, haut | Bas, Haut |
| Volume | Croix gauche, droite | Croix gauche, droite | Gauche, Droite |
| Changer d'onglet | L1, R1 | LB, RB | PagePrec, PageSuiv |
| Pause, ouvrir une conversation | Croix (✕) | A | Espace |
| Couper le son | Carré | X | M |
| J'aime | Triangle | Y | L |
| Quitter, revenir à la liste | Rond | B | Retour arrière |

## Réglages

`TikTok.ini` se crée à côté de `TikTok.asi` au premier lancement. Il est relu en pleine partie.

| Réglage | Effet |
| --- | --- |
| `Volume=100` | Volume de départ, de 0 à 100 |
| `OpenWithPhone=0` | 1 : TikTok s'ouvre dès que le téléphone sort |
| `Help=1` | 0 : garde les commandes du jeu en bas à droite |
| `Symbols=auto` | Boutons de l'aide : `auto`, `playstation` ou `xbox` |
| `NextKey`, `LikeKey`... | Touches du clavier |

## Si ça ne marche pas

Le problème est écrit sur l'écran du téléphone ou dans `TikTok.log`, à côté de `TikTok.asi`. Ce journal ne contient ni pseudo ni message.

- **Pas de `TikTok.log`** : `TikTok.asi` n'est pas dans le bon dossier.
- **Images saccadées ou noires** : ajoute `Images=navigateur` dans `TikTok.ini`.
- **Pas d'aide en bas à droite** : le journal dit pourquoi, à la ligne « Aide ».

## Comment ça marche

TikTok tourne dans un navigateur WebView2 sans fenêtre. Windows en donne chaque image, que le mod copie sur l'écran du téléphone au moment où le jeu finit de le dessiner. L'aide est copiée de la même façon dans l'image d'interface du jeu.

| Fichier | Rôle |
| --- | --- |
| `src/web.cpp` | Le navigateur, ses deux pages et les onglets |
| `src/page.js` | L'interface TikTok affichée sur le téléphone |
| `src/screen.cpp` | L'écran du téléphone, dans Direct3D 12 |
| `src/plane.cpp`, `src/hud.cpp`, `src/help.cpp` | L'aide dans le HUD du jeu |
| `src/pad.cpp` | La manette |
| `src/phone.cpp`, `src/tiktok.luau` | L'ouverture, la fermeture et l'icône |

## Compiler

Sous Linux ou WSL (Debian, Ubuntu) :

```sh
sudo apt install g++-mingw-w64-x86-64-posix
sh build.sh
```

Le résultat est `build/TikTok.asi`.

## Crédits

- L'idée vient de [gta6-tiktok-mod](https://github.com/dimovitus/gta6-tiktok-mod), de dimovitus. Le code a été entièrement réécrit.
- Lettres de l'aide : [DINish](https://github.com/playbeing/dinish), licence SIL OFL ([`src/DINish-OFL.txt`](src/DINish-OFL.txt)).
- Le nom et le logo TikTok appartiennent à TikTok.
