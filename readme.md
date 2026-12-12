# lucky

A read-only chess overlay. It watches a browser window, reads the board, and asks Stockfish what to play. It does not click, move the mouse, or inject anything into the page.

> Windows does work sufficiently while Linux and macOS builds are eventually wanted, if you're able to contribute and help out for cross-compatibility I'll be very grateful!

The project licensed under [GPL-3.0-or-later](LICENSE). Third-party licenses are listed in [attribution.md](attribution.md).

## How it works

lucky is a side panel plus a click-through arrow layer over the board you already have open.

1. Home places a rectangle on the browser. That rectangle is the only board the program reads. It is stored in `config.json` next to the executable, and nothing else writes it.
2. Insert shows or hides the panel and the arrows.
3. Each pass calls `PrintWindow` on the browser and crops the saved rectangle. The crop is the board, not the desktop.
4. Squares are compared with the previous frame. A move is accepted only after two frames agree, the piece counts still make sense, and the result is a legal move from the position already committed. Holding the left mouse button does not commit a move.
5. Changed squares go through a small 13-class network (`pieces/piece_classifier.onnx`) when that file is present. Otherwise the learned piece images in `pieces/` are used.
6. The committed position becomes a FEN. Stockfish, started as its own process, searches it over UCI. The two programs are not linked together.
7. On your turn the colored arrows are your moves. On their turn the colored arrows are your answer and the cyan arrow is their move. Green, yellow, and orange are the first three lines. The panel shows the same lines and an eval bar.

Your color is whichever side sits on the bottom of the board. Whose turn it is comes from the move that was just played, or from the last-move highlight when a position is read with no move before it. The starting position is white to move.

Learn on the start position records the piece set from either side. Learn again during a game updates that set. It does not reset the game.

## Performance

The vision loop waits 50 ms between passes. On a current Windows desktop the costs split like this:

| Step                                      | Typical cost                                                                                                |
| ----------------------------------------- | ----------------------------------------------------------------------------------------------------------- |
| Browser `PrintWindow` plus the board crop | 30-50 ms. This is the slow part.                                                                            |
| Dirty-square diff when the board is still | under 1 ms. The network is not run.                                                                         |
| Network on the squares that changed       | a few milliseconds.                                                                                         |
| Network on all 64 squares                 | about 130-170 ms. This runs at startup, after a weak read, or when the position is illegal.                 |
| Stockfish                                 | its own process. The overlay does not wait for the search to finish. A newer position stops the old search. |

The capture bitmap and the crop buffer are kept and recreated only when the window size changes. Square features for the network are packed into one batch.

## Building

You need Visual Studio 2022 or newer Build Tools with the C++ workload, CMake, Ninja, and [vcpkg](https://github.com/microsoft/vcpkg) checked out at `%USERPROFILE%\vcpkg`.

From the repository root:

```bat
build.bat
build.bat release
```

`build.bat` with no argument is the dev preset. It is a Release build with debug info. The executable and `stockfish.exe` land in `build\files\dev`. Stockfish's net and the Maia weights are downloaded into `build\files\dev\engines\networks`. The release preset lands in `build\files\release`.

The first configure builds the vcpkg libraries, including OpenCV with the DNN module. That takes a while. Later builds only recompile lucky.

`piece_classifier.onnx` is not part of the normal build. Turn the trainer on, then build it:

```bat
cmake --preset dev -DLUCKY_TRAINER=ON
cmake --build --preset dev --target lucky_train
build\files\dev\lucky-train.exe --out build\files\dev\pieces\piece_classifier.onnx
```

`LUCKY_TRAINER` defaults to off, so `build.bat` does not compile the trainer. Pass `--pieces` with folders of `wP.png` through `bK.png` when you want real artwork. Without that file, lucky uses the piece images under `pieces\`.

## Layout

```
source/lucky/entry           process start, DPI, log file
source/lucky/sdk/session     the running loop
source/lucky/sdk/vision      capture, squares, classifier, board suggestion
source/lucky/sdk/engine      Stockfish process, UCI parser, position tracker
source/lucky/sdk/render      panel, arrows, the four tabs
source/lucky/utils           settings file
source/lucky/third_party     Stockfish sf_19 and chess-library 0.9.12 submodules
source/train/entry           trainer start
source/train/sdk             samples, the fit, and the onnx export
```

Headers live in `namespace lucky`. A function written in a `.cxx` file is `lucky::type_t::method`, not a second `namespace lucky` wrapped around the file. File-local helpers are `static` at global scope and spell `lucky::` when they need a project type. Locals use `auto`. There are no anonymous namespaces, no comments in the sources, and no `m_` prefixes. Types end in `_t`. Member functions use a trailing return type.

## Contributors

Linux and macOS are the two ports that would help. A capture backend that can read one window, and a window backend that can draw the panel and the click-through arrows, are enough to move the rest across. The Win32 and Direct3D 11 code should stay behind that boundary instead of being copied into ifdefs through the vision and engine code.

Stockfish in `third_party/engines/stockfish` and chess-library stay as their authors shipped them. The build downloads the default Stockfish 19 net and the Maia weights into `engines/networks`. Berserk, Obsidian, PlentyChess, and Caissa download the networks they embed. The Engine tab lists whatever `.nnue` and `.pb.gz` files are there.

## License

lucky is free software under the GNU General Public License, version 3 or any later version. The full text is in [LICENSE](LICENSE).

You can use it, study it, change it, and share it. You can charge money for a copy or for support. You cannot take this code, close the source, and sell that closed version. If you distribute a modified version, you distribute the source of that version under the same license.

Libraries this program is built with keep their own licenses. Those are named in [ATTRIBUTION.md](ATTRIBUTION.md). Stockfish is GPL-3.0 as well, and it is shipped as a separate executable.
