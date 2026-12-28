# Developer tools

| Tool | What it does | When to use it |
|---|---|---|
| `csv2def.c` | Turns `data/registry/*.csv` into C headers (`build/gen/`), checking the sheets | Run automatically by `make` |
| `build_worlds.sh` | Builds every `data/worlds/*.cmds` script into a region file and prints its validation | After changing generation tools or the example scripts |
| `judge_region.sh` | Builds one script, validates it and renders a screenshot | Reviewing a single region |
| `build_sheets.py` | Draws the generated tile sheet `assets/gen.bmp` (and `assets/src/gen_preview.png`) | Adding or changing a generated sprite (needs Python 3 + Pillow) |
| `make_assets.py` | Rebuilds `assets/tiles.bmp` and `assets/font.bmp` from the Kenney 1-bit pack and a TTF font | Rarely; only if the 1-bit sheet or font changes |
| `convert_v1_regions.py` | Converts old REGION v1 files (one glyph per type) to v2 (class glyphs + type grids) | Once, for region files made before 2026-12-28 |
