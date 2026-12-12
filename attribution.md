# Attribution

chess-luck is GPL-3.0-or-later. The programs and libraries below stay under the licenses their authors chose. This list is the set linked or shipped from this repository. Versions move with vcpkg and with the copies under `source/lucky/third_party`.

## Shipped in the tree

| Piece | Where | License |
| --- | --- | --- |
| [Stockfish](https://github.com/official-stockfish/Stockfish) | `source/lucky/third_party/engines/stockfish` (tag sf_19) | GPL-3.0-or-later. See `Copying.txt` in that directory. The default net `nn-1a298aa575a0.nnue` is downloaded at build time from the Stockfish network repository, CC0. |
| [chess-library](https://github.com/Disservin/chess-library) | `source/lucky/third_party/chess-library` (0.9.12) | MIT. Copyright (c) 2023 disservin. |

Stockfish is built as its own executable and talked to over UCI. It is not linked into `lucky.exe`.

## Linked through vcpkg

| Library | Role | License |
| --- | --- | --- |
| [OpenCV](https://opencv.org) | image crop, DNN inference for the piece network | Apache-2.0 |
| [spdlog](https://github.com/gabime/spdlog) | log file | MIT. Copyright (c) 2016 Gabi Melman. |
| [fmt](https://github.com/fmtlib/fmt) | formatting used by spdlog | MIT. Copyright (c) 2012 - present, Victor Zverovich and {fmt} contributors. |
| [Dear ImGui](https://github.com/ocornut/imgui) | the side panel | MIT. Copyright (c) 2014-2026 Omar Cornut. |
| [ImPlot](https://github.com/epezent/implot) | linked with the panel | MIT. Copyright (c) 2020 Evan Pezent. |
| [glaze](https://github.com/stephenberry/glaze) | `config.json` | MIT. Copyright (c) 2022 Stephen Berry. |
| [protobuf](https://github.com/protocolbuffers/protobuf) | pulled in by the OpenCV DNN module | BSD-3-Clause |
| [Abseil](https://github.com/abseil/abseil-cpp) | pulled in by protobuf | Apache-2.0 |
| [flatbuffers](https://github.com/google/flatbuffers) | pulled in by the OpenCV DNN module | Apache-2.0 |
| [libpng](http://www.libpng.org/pub/png/libpng.html) | PNG support in OpenCV | libpng license (PNG Reference Library License version 2) |
| [zlib](https://zlib.net) | compression used by libpng and others | zlib license |

The exact license texts are installed with the vcpkg packages under `build/dev/vcpkg_installed` after a configure, and upstream with each project.

## Not a dependency

`tools/train_piece_net.py` trains a piece network for this program. The weights in `models/` of other chess-vision repositories are not shipped here.
