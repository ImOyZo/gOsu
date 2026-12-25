# gOsu

McOsu, the engine it runs on (McEngine) and the Lagoon default skin in one repository.

- `src/App/Osu`: the game, from [McOsu](https://github.com/McKay42/McOsu)
- `src/Engine`, `src/GUI`, `src/Util`, `libraries`: the engine, from [McEngine](https://github.com/McKay42/McEngine)
- `build`: the working directory the game runs in, with Lagoon in `build/materials`

## Build and run

On Windows, run `build_unity.bat` and then `run.bat`. See [README.McEngine.md](README.McEngine.md) for the compiler you need and for other platforms.
More about the game is in [README.McOsu.md](README.McOsu.md).

## Release

After building, run `make_release.bat`. It creates `release/gOsu-windows.zip` with everything needed to play, without your own scores and settings.

## Licences

- McOsu is under the GNU GPL v3: [LICENSE.McOsu](LICENSE.McOsu)
- McEngine is under the MIT License: [LICENSE.McEngine](LICENSE.McEngine)

The game built from this repository combines both, so it is distributed under the GPL v3. The files in `libraries` and the bundled DLLs keep their own licences.
