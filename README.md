# Silverland

Ampli guitare VST3 pour Windows et REAPER, dans l'esprit des Fender Blackface AB763 et du
Dumble Steel String Singer : clean ample, « edge of breakup » réactif au toucher et au volume
de la guitare.

Projet personnel. Ce n'est ni un clone, ni un produit affilié aux marques citées.

## État

| Phase | Contenu | État |
|---|---|---|
| P0 | Dépôt, règles, ADR, CI ; prises DI et écoute des témoins | en cours |
| P1 | Tête d'ampli complète, baffle intégré, façade, application autonome | acceptée à l'écoute le 25/12/2026 |
| P2 | Calibration à l'oreille | au fil des retours |
| P3 | Reverb à ressorts, sag, choix de baffles et de micros | en cours |
| P4 | Pédales avant l'ampli, delay et reverb de pièce après | à venir |
| P5 | Presets, accordeur, façade définitive | à venir |

Le but, le son visé et la chaîne complète : [docs/brief.md](docs/brief.md).

## Construire

Prérequis : Visual Studio Build Tools 2022 avec les composants C++ et CMake. JUCE et Catch2
sont téléchargés à la première configuration, à des versions figées et vérifiées par empreinte.

```powershell
powershell -ExecutionPolicy RemoteSigned -File tools\check.ps1     # tout vérifier
powershell -ExecutionPolicy RemoteSigned -File tools\install.ps1   # installer le VST3 et l'application
```

## Documentation

- [docs/brief.md](docs/brief.md) : ce qu'on construit, et dans quel ordre.
- [docs/reaper](docs/reaper) : fiches d'essai, à faire guitare en main. La dernière : [p3.md](docs/reaper/p3.md).
- [CLAUDE.md](CLAUDE.md) : règles de développement et invariants temps réel.
- [docs/adr](docs/adr) : décisions structurantes et alternatives écartées.
- [docs/listening](docs/listening/README.md) : prises DI, témoins et journal d'écoute.
