# Changelog

## [0.1.9](https://github.com/Endika/flipper-tutu/compare/v0.1.8...v0.1.9) (2026-12-04)


### Bug Fixes

* rebuild for firmware 1.5.1 (API 88.2) ([8d3ecf6](https://github.com/Endika/flipper-tutu/commit/8d3ecf6431cfada9010d658339490ac839e6a8f4))

## [0.1.8](https://github.com/Endika/flipper-tutu/compare/v0.1.7...v0.1.8) (2026-09-25)


### Bug Fixes

* never overwrite unreadable progress ([6881b67](https://github.com/Endika/flipper-tutu/commit/6881b6730462239d2c180b703bacb3a03d4f3c3f))

## [0.1.7](https://github.com/Endika/flipper-tutu/compare/v0.1.6...v0.1.7) (2026-09-05)


### Bug Fixes

* make cppcheck clean under 2.21 ([abe557c](https://github.com/Endika/flipper-tutu/commit/abe557c53afd60620bf5b5850c67b2883f762c16))

## [0.1.6](https://github.com/Endika/flipper-tutu/compare/v0.1.5...v0.1.6) (2026-07-09)


### Bug Fixes

* **ci:** build the release FAP against stable SDK channel not dev ([b2c1a09](https://github.com/Endika/flipper-tutu/commit/b2c1a09371fb0a5c32d9553c7357c886302aac4b))

## [0.1.5](https://github.com/Endika/flipper-tutu/compare/v0.1.4...v0.1.5) (2026-06-09)


### Bug Fixes

* **assets:** downscale catalog screenshots to 512x256 device resolution ([fba6fef](https://github.com/Endika/flipper-tutu/commit/fba6fef85a9ca040492086fc698e20791dc75a07))

## [0.1.4](https://github.com/Endika/flipper-tutu/compare/v0.1.3...v0.1.4) (2026-06-06)


### Bug Fixes

* **ui:** icon now depicts the puzzle board with the hero car exiting ([29c45a6](https://github.com/Endika/flipper-tutu/commit/29c45a6252f0c05c57bc50c75e0edf1e2c13e4fc))

## [0.1.3](https://github.com/Endika/flipper-tutu/compare/v0.1.2...v0.1.3) (2026-06-06)


### Bug Fixes

* sync version.h with release-please (inline marker, was stuck at 0.1.0) ([1ba1d49](https://github.com/Endika/flipper-tutu/commit/1ba1d495ffd1df0ba46594eb2eb711596ad9b687))

## [0.1.2](https://github.com/Endika/flipper-tutu/compare/v0.1.1...v0.1.2) (2026-06-06)


### Bug Fixes

* **ui:** add app icon, clearer exit arrow, fix menu footer and credits layout ([d19b2a8](https://github.com/Endika/flipper-tutu/commit/d19b2a8077a8e91850f134bf7c59f0f190ebee3d))

## [0.1.1](https://github.com/Endika/flipper-tutu/compare/v0.1.0...v0.1.1) (2026-06-06)


### Features

* **app:** game screen rendering and cycle-and-slide controls ([45b5392](https://github.com/Endika/flipper-tutu/commit/45b53928a68a0938302cc99a289f4374a77bfb39))
* **app:** level-select menu, win flow, progression and credits screen ([ca6a85b](https://github.com/Endika/flipper-tutu/commit/ca6a85b1a3aaf560317a1dab6f770a2102366a11))
* **data:** embed 100-level bank with generator and integrity test ([ea36efd](https://github.com/Endika/flipper-tutu/commit/ea36efd1d9d77fdfab9e245bd56a5819bcdb44f7))
* **data:** steepen difficulty tail, raise ceiling to 24 moves (hard from ~L75) ([a1968c4](https://github.com/Endika/flipper-tutu/commit/a1968c440aa05508318ce22f62701ae19014d787))
* **domain:** board model with moves, win check and spatial cycling ([1b67db5](https://github.com/Endika/flipper-tutu/commit/1b67db5579e41a0828fb5ae125dc4866fccfaac3))
* **domain:** TutuLevel data type ([a7d339e](https://github.com/Endika/flipper-tutu/commit/a7d339e01fe48e012b832343f31ad8255715549c))
* **persistence:** progress unlock/completion pure helpers ([f8497c4](https://github.com/Endika/flipper-tutu/commit/f8497c4014489bdf1c70628dbe6e091627f7bb5d))
* **platform:** SD storage port for progress blob ([2ea7582](https://github.com/Endika/flipper-tutu/commit/2ea7582b9a1118d57f5f8380763cdf668f2e4dd2))


### Bug Fixes

* **app:** short Back exits a level; cleaner level-select cells; fit HUD hints ([98a89b8](https://github.com/Endika/flipper-tutu/commit/98a89b87f73e6192a8757620ac64b9dcc35a8909))
