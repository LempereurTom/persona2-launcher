# Fixes applied to the recompilation

One folder per pinned release of Saumayd's Persona2-PSP-Recomp (`../upstream.json`). Each file
replaces its counterpart in `source/` of the official release zip. They are Saumayd's code (MIT,
`LICENSE-Persona2-PSP-Recomp.txt`) with our fixes.

## v1.2 (prerelease, default)

Our v1.1 fixes were merged upstream (PRs #4, #21 to #24) and are in v1.2, except one:

| File | Fix |
| --- | --- |
| `p2_sdl_host.cpp`, `.hpp` | F1 menu with a controller: holding a d-pad direction repeats (after 400 ms, then every 100 ms) |

## v1.1 (stable)

| File | Fix |
| --- | --- |
| `p2_discord_rpc.cpp` | `std::terminate` on every exit (Discord singleton destroyed before the host) |
| `p2_texture_pack.cpp`, `.hpp` | PPSSPP texture-pack keys (Karasu / Grimoire HD packs now apply); pack image no longer copied on every draw (IS menus 17 → 54 FPS) |
| `p2_d3d11_gpu.cpp`, `p2_sdl_gpu.cpp` | HD portraits lost after a few lines (pack looked up before the "dynamic texture" heuristic) |
| `p2_sdl_host.cpp`, `.hpp` | F1 menu with a controller: d-pad no longer counted twice (hat ignored for gamepads), key repeat |
| `p2_prompt_glyphs.cpp` | green and pink squares on IS sprites (button-prompt sheet detection too loose) |

The launcher embeds them and writes them over the downloaded release when it installs the
recompilation itself (`{data}/recomp/Persona2-Recompiler-<version>`), only if each original matches
the SHA-256 listed in `upstream.json`. A recompilation you installed yourself is never modified.
