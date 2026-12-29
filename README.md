# Silverland

A boutique-style guitar amp for Windows, as a VST3 plugin and a standalone app.

![The amp](.github/screenshots/amp.jpg)

## Install

1. Download `Silverland-x.y.z-installeur.exe` from the [releases](../../releases).
2. Close your DAW and run it. No administrator rights needed.
3. In your DAW, add **VST3: Silverland**, or open **Silverland** from the Start menu.

The installer is not signed: if Windows warns you, click *More info*, then *Run anyway*.
To update, run the newer installer over the old version. Your presets are kept.

Windows 10 or 11, 64-bit. The interface is in French.

## Screenshots

| Pedals | Cabinet | Rack |
|---|---|---|
| ![Pedals](.github/screenshots/pedals.jpg) | ![Cabinet](.github/screenshots/cabinet.jpg) | ![Rack](.github/screenshots/rack.jpg) |

## What it is

Plug in, turn a knob, play. The amp and the pedals are modelled from their circuits, component by
component, with no captures and no impulse responses to load.

- **Amp**: a 50 W tube head between American cleans and singing leads. It cleans up when you turn
  your guitar down.
- **Pedals**: compressor, overdrive, germanium fuzz and chorus.
- **Cabinet**: an open-back 1x12, with a microphone you can move.
- **Rack**: a tape echo, and a reverb with five modes (Room, Plate, Hall, Shimmer, Spring).
- **And also**: a noise gate, a tuner, 36 presets and as many of your own as you like.

## Build it yourself

You need the Visual Studio Build Tools 2022, with C++ and CMake.

```powershell
powershell -ExecutionPolicy RemoteSigned -File tools\check.ps1     # build and test
powershell -ExecutionPolicy RemoteSigned -File tools\package.ps1   # make the installer
```

## License

[GNU AGPL v3](LICENSE). Made in C++20 with [JUCE](https://juce.com) and
[others](THIRD-PARTY.txt). A personal project, not affiliated with any amp or pedal maker.
VST and ASIO are trademarks of Steinberg Media Technologies GmbH.
