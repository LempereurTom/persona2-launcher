# Fixes applied to the recompilation

These files replace their counterparts in Saumayd's Persona2-PSP-Recomp **v1.1**
(`source/` of the official release zip, pinned by SHA-256 in `../upstream.json`). They are
Saumayd's code (MIT, `LICENSE-Persona2-PSP-Recomp.txt`) with our fixes, which we intend to
propose upstream:

| File | Fix |
| --- | --- |
| `p2_discord_rpc.cpp` | `std::terminate` on every exit (Discord singleton destroyed before the host) |
| `p2_texture_pack.cpp`, `.hpp` | PPSSPP texture-pack keys (Karasu / Grimoire HD packs now apply); pack image no longer copied on every draw (IS menus 17 → 54 FPS) |
| `p2_d3d11_gpu.cpp`, `p2_sdl_gpu.cpp` | HD portraits lost after a few lines (pack looked up before the "dynamic texture" heuristic) |
| `p2_sdl_host.cpp`, `.hpp` | F1 menu with a controller: d-pad no longer counted twice (hat ignored for gamepads), key repeat |
| `p2_prompt_glyphs.cpp` | green and pink squares on IS sprites (button-prompt sheet detection too loose) |

The launcher embeds them and writes them over the downloaded release when it installs the
recompilation itself (`{data}/recomp`), only if each original matches the SHA-256 listed in
`upstream.json`. A recompilation you installed yourself is never modified.
