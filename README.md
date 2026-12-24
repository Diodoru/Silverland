# Silverland

Ampli guitare VST3 pour Windows et REAPER, dans l'esprit des Fender Blackface AB763 et du
Dumble Steel String Singer : clean ample, « edge of breakup » réactif au toucher et au volume
de la guitare.

Projet personnel. Ce n'est ni un clone, ni un produit affilié aux marques citées.

## État

| Phase | Contenu | État |
|---|---|---|
| P0 | Dépôt, règles, ADR, CI ; prises DI et écoute des témoins | en cours |
| P1a | Coque VST3 : gains, slot IR, éditeur simple | en cours |
| P1b | Outil de rendu et de mesure `lab`, puis trois triodes, tone stack, puissance simple | à venir |
| P1c | Inverseur, mémoire de grille, contre-réaction, un par un et débrayables | à venir |
| P2 | MVP et calibration à l'oreille | à venir |
| P3 | Façade, Presence, reverb, sag, switches Dirty et boosts | à venir |

## Construire

Prérequis : Visual Studio Build Tools 2022 avec les composants C++ et CMake. JUCE et Catch2
sont téléchargés à la première configuration, à des versions figées et vérifiées par empreinte.

```powershell
powershell -ExecutionPolicy RemoteSigned -File tools\check.ps1     # tout vérifier
powershell -ExecutionPolicy RemoteSigned -File tools\install.ps1   # installer le VST3 pour REAPER
```

## Documentation

- [CLAUDE.md](CLAUDE.md) : règles de développement et invariants temps réel.
- [docs/adr](docs/adr) : décisions structurantes et alternatives écartées.
- [docs/listening](docs/listening/README.md) : prises DI, témoins et journal d'écoute.
