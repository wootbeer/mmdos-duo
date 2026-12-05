Mega Man DOS Duo
================

A decomp of the two DOS Mega Man games by Hi-Tech Expressions, and (to come) one PC and Android port that plays both.

- **Mega Man** (1990), `MM.EXE`
- **Mega Man 3: The Robots are Revolting** (1992), `MM3.EXE`

This is an unofficial fan project, not affiliated with Capcom or Hi-Tech Expressions. No game files are included. You need your own copy to play.

Status
------

| Game | Source | Builds to the original | Instructions | Relocations |
|---|---|---|---|---|
| Mega Man | `decomp/mm1/MM.ASM` | MM.EXE, SHA-1 `6681f504f208a59bfd29af5eb97c43abfb9d71bd` | 5,740 | 176 |
| Mega Man 3 | `decomp/mm3/MM3.ASM` | MM3.EXE, SHA-1 `b3e8eab6c477a9e3466039e4742ed5103e0d8b44` | 10,347 | 24 |

Both games were written in 8086 assembly (MASM), not C, so the decomp is assembly source that builds back to the exact bytes of the shipped executables, EXEPACK and all.
The two decomps stay separate and untouched, as the historical record. The C version and the port are built on top of them.
See [docs/PLAN.md](docs/PLAN.md) for the road map and [docs/NOTES.md](docs/NOTES.md) for how the originals are put together.

Building the decomp
-------------------

Needs Python 3 and [NASM](https://www.nasm.us/) 2.15 or newer. Works the same on Windows, Linux and WSL.

```
python tools/build.py
```

Writes `build/mm1/MM.EXE` and `build/mm3/MM3.EXE` and checks them against the originals. No game files are needed for this.

Game Files
----------

Put your game folders in `gamefiles/mm1` and `gamefiles/mm3` (ignored by git). Only the tools that regenerate sources from the originals and the test rig use them.

| Game | Files |
|---|---|
| Mega Man | MM.EXE, *.FRM, *.BLK, *.BIN, *.SCN, *.STA |
| Mega Man 3 | MM3.EXE, *.VFR, *.ZBL, *.ZSC, *.STA |

Layout
------

| Path | What |
|---|---|
| `decomp/mm1`, `decomp/mm3` | The games' assembly source, and the EXEPACK stub each EXE carries |
| `decomp/masm.inc` | Macros so NASM writes the same encodings MASM did |
| `rig/` | Test rig: an 8086 PC in C that runs the original games (development only) |
| `tests/` | Input scripts for the rig |
| `tools/build.py` | Builds both EXEs and checks them |
| `tools/mz.py` | MZ files and LINK /EXEPACK, unpack and pack |
| `tools/gen_asm.py`, `tools/gen_stub.py` | Made the first sources from the originals (run once, needs `pip install capstone`) |
| `tools/games.py` | What the tools know about each game |
| `docs/` | Notes and plan |

License
-------

The project's own code and tools are MIT, see [LICENSE](LICENSE). The games remain the property of their rights holders.
