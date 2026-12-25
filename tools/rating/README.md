# Rating prototype

Rates osu! maps with the new gOsu rating system. The system itself is described in [docs/RATING_DESIGN.md](../../docs/RATING_DESIGN.md).

It only reads maps. It is not part of the game, and it never writes to your osu! folder.

## Build

Run `build.bat`. It needs the same `g++` as the game.

## Use

```
rating.exe --find "freedom dive"
rating.exe --find "freedom dive" --mods HDDT
rating.exe --sort speed --top 20 --sample 10
rating.exe --csv all.csv
rating.exe --find "freedom dive" --score 97.5
rating.exe --plays
rating.exe --help
```

`--plays` shows the hit data which the game saved for your plays (`build/hitdata.db`). The counts and unstable rate must match the results screen.

Without `--songs`, it uses the song folder from the game's own settings.

Rating a whole library can take a few minutes the first time, because every map is read from disk. `--sample 10` rates only every 10th map.

## Tune

All numbers are in `rating.cfg`. Change one, save, and run it again. No rebuild needed.
The game does not read this file. To use new numbers there, copy them to `OsuRating.h` and rebuild the game.

## Files

| File | Purpose |
|---|---|
| [`OsuRating.h`](../../src/App/Osu/OsuRating.h) | The rating system, the same file the game uses |
| `BeatmapReader.h` | Reads `.osu` files the same way the game does |
| `GameTypes.h`, `shim/` | Small stand-ins for game and engine code |
| `main.cpp` | Command line and map search |

The slider and difficulty code is taken directly from `src/App/Osu`, so it always matches the game. To check that maps are still read correctly, compare the `stars` column of the csv with the star ratings in osu!.

## Not included yet

Tech, the short map penalty, the low score penalty, and player ratings.
