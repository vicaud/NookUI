# NookUI

Une « Dynamic Island » pour Windows : une petite pilule noire en haut de l'écran qui s'ouvre pour afficher le lecteur multimédia, un minuteur, un chronomètre, une étagère de fichiers et des notifications.

Construite sur le moteur **[Vibrance](https://github.com/project-vibrance)** (vibranceUI) de 59xa et de l'équipe project-vibrance.

<p align="center">
  <img src="docs/apercu-bureau.jpg" width="100%" alt="NookUI en pilule en haut d'un écran ultra-large">
</p>

<p align="center">
  <img src="docs/pilule.png" width="70%" alt="La pilule : pochette et visualiseur">
</p>

| Lecteur | Minuteur |
|:---:|:---:|
| <img src="docs/lecteur.png" alt="Lecteur multimédia"> | <img src="docs/minuteur.png" alt="Minuteur"> |
| **Chronomètre** | **Étagère** |
| <img src="docs/chronometre.png" alt="Chronomètre"> | <img src="docs/etagere.png" alt="Étagère de fichiers"> |
| **Liquid glass (bêta)** | **Réglages** |
| <img src="docs/liquid-glass.png" alt="Fond Liquid glass"> | <img src="docs/reglages-apparence.png" alt="Réglages d'apparence"> |

## Fonctions

- Lecteur multimédia (Spotify, YouTube, etc.) avec pochette, visualiseur, barre de progression et commandes
- Minuteur et chronomètre, avec durées favorites
- Étagère : glisser-déposer de fichiers dans l'île
- Bandeaux : volume, luminosité, batterie, presse-papiers, appareils Bluetooth, notifications Windows
- Mode Ne pas déranger automatique en plein écran
- Modes Classique, Compact et Veille (widgets façon StandBy : horloge, calendrier, météo, lecteur, minuteur)
- Fonds Solide, Acrylic / Blur et Liquid glass (bêta)
- Réglages complets : placement, taille, thème, couleur d'accent, langue, sons

## Installation

Télécharger `NookUI-v68.zip` dans les [Releases](https://github.com/vicaud/NookUI/releases/latest), le décompresser et lancer `NookUI.exe`.

Le Liquid glass (bêta) demande les droits administrateur et modifie l'affichage de Windows (DWM). Il peut gêner certains anti-triche de jeux. En cas de problème, repasser sur Acrylic / Blur.

## Plateformes

Windows 10 (22H2) et Windows 11 uniquement pour l'instant.

## Compilation

Compilé avec LLVM-MinGW et le SDK vibranceUI :

```
cmake -S . -B build -DCMAKE_PREFIX_PATH=<chemin du SDK vibranceUI> -DCMAKE_TOOLCHAIN_FILE=<toolchain llvm-mingw>
cmake --build build
```

## Crédits

- Moteur : [Vibrance / vibranceUI](https://github.com/project-vibrance), par 59xa et l'équipe project-vibrance
- Police : Inter (SIL Open Font License)
- Sons : SoundKit, domaine public (CC0) — voir `assets/sounds/CREDITS.txt`
- Météo : Open-Meteo
