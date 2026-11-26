# Third-party software

| Component | Version | Licence | Use |
|---|---|---|---|
| [JUCE](https://juce.com) | 8.0.15 | AGPLv3 / commercial | plugin framework |
| [NeuralAmpModelerCore](https://github.com/sdatkinson/NeuralAmpModelerCore) | v0.6.0 | MIT (Copyright (c) 2023 Steven Atkinson) | NAM model playback (A1, A2-Full / A2-Lite, LSTM, containers) |
| [Eigen](https://eigen.tuxfamily.org) | 3.4.0 | MPL 2.0 | linear algebra for NAM |
| nlohmann/json (bundled with NAM core) | – | MIT | .nam parsing |
| [Catch2](https://github.com/catchorg/Catch2) | v3.16.1 | BSL-1.0 | unit tests only |
| Lobster, Bebas Neue, Cutive Mono | – | SIL OFL 1.1 (see `resources/fonts/`) | GUI fonts |

All are fetched at build time by CMake (FetchContent); the fonts are in the repository.
