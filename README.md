# Silverland

Ampli guitare VST3 pour Windows et REAPER, dans l'esprit des Fender Blackface AB763 et du
Dumble Steel String Singer : clean ample, « edge of breakup » réactif au toucher et au volume
de la guitare.

Projet personnel. Ce n'est ni un clone, ni un produit affilié aux marques citées.

## État

| Phase | Contenu | État |
|---|---|---|
| P0 | Dépôt, règles, ADR, CI ; prises DI et écoute des témoins | en cours |
| P1 | Tête d'ampli complète, application autonome | acceptée à l'écoute le 25/12/2026 |
| P2 | Calibration à l'oreille | au fil des retours |
| P3 | Reverb à ressorts | acceptée, simplifiée en P4 |
| P4 | Ampli d'après le manuel, écho, une seule reverb en rack, presets, interface en images | acceptée le 28/12/2026 |
| P5 | Compresseur, overdrive, fuzz, chorus, accordeur, 36 sons | acceptée au premier essai le 28/12/2026 |
| P6 | Gate (porte de bruit), audit complet | à essayer |

Le but, le son visé et la chaîne complète : [docs/brief.md](docs/brief.md).

## Construire

Prérequis : Visual Studio Build Tools 2022 avec les composants C++ et CMake. JUCE et Catch2
sont téléchargés à la première configuration, à des versions figées et vérifiées par empreinte.

```powershell
powershell -ExecutionPolicy RemoteSigned -File tools\check.ps1     # tout vérifier
powershell -ExecutionPolicy RemoteSigned -File tools\install.ps1   # installer le VST3 et l'application
powershell -ExecutionPolicy RemoteSigned -File tools\package.ps1   # fabriquer l'installeur, pour un autre PC
```

Un tag `v0.7.1` poussé sur GitHub fabrique le même installeur et le dépose en brouillon dans les Releases, si le
dépôt est privé ([ADR 0010](docs/adr/0010-installeur.md)).

## Documentation

- [docs/brief.md](docs/brief.md) : ce qu'on construit, et dans quel ordre.
- [docs/reaper](docs/reaper) : fiches d'essai, à faire guitare en main. La dernière : [p6.md](docs/reaper/p6.md).
- [CLAUDE.md](CLAUDE.md) : règles de développement et invariants temps réel.
- [docs/adr](docs/adr) : décisions structurantes et alternatives écartées.
- [docs/listening](docs/listening/README.md) : prises DI, témoins et journal d'écoute.
