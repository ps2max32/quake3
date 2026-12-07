# Quake III Arena on maxsdk (PS2)

ioquake3 built for the PS2 with `libs/maxsdk` (clang, R5900) by `Makefile`; the port is in
`code/ps2/`, and the engine changes are under `#ifdef __PS2__`.

```
make [FRAMES=n] [ARGS="+map q3dm1"]     $(OUT)/quake3.elf (build/games/quake3)
make run                                 copies the retail baseq3/pak*.pk3 (Q3DATA) to
                                         build/pcsx2-test/baseq3 and runs it in PCSX2
make pak                                 build/pcsx2-test/baseq3/ps2tex.pk3: the textures
                                         as 8-bit paletted ones and ps2snd.pk3: the
                                         sounds as SPU ADPCM (tools/ps2conv on the PC)
make convert                             CONVERT.ELF: the same converter on the PS2 (the
                                         game.ini's setup=: the user's data made there
                                         after its download or when Play finds it not made,
                                         without a screen: the shell shows the progress;
                                         ps2/<game>/ beside the game)
```

`REN=gl1` (the default) builds renderergl1 on libgl, `REN=ps2` the PS2's own renderer
(`code/renderer_ps2`, `PLAN-PS2.md`). `make package` makes the store's package, `quake3`:
the PS2's own renderer.

`FRAMES=n` ends the program after n frames with a picture (`host:quake3.tga`) and the test end
marker; `ARGS` is added to the command line.

| Part | How |
|---|---|
| Renderer | renderergl1 on `libs/libgl` (OpenGL 1.1 subset on the GS, shared with `games/quake1` and `quake2`); `code/ps2/ps2_glimp.c` points the `qgl*` at it. The system's video mode (the shell's settings: 480i, 576i, 480p, 720p, ...) or 1080i, beam racing, 16 or 24-bit colour (below), mipmaps, trilinear; the world's static surfaces are display lists (DMA chains the frame calls), those of one shader called together (`glCallLists`: one set of GS state a pass). The entities' MD3 models are drawn by VU1 (`r_ps2models 1`, the default; `code/ps2/q3model.hlsl`, `RB_PS2_DrawModel` in `tr_shade.c`): the two frames' vertices go to it as the file has them (shorts and the normal's two angles), blended and lit there, with the file's texture coordinates or `tcGen environment`'s, gathered by libgl along the surface's strips; so for the shaders whose stages need no more (about four in five surfaces in demo four) and the models wholly in view, beyond the near plane; the others are built on the EE as before. `r_ps2models 2` draws those of VU1 in magenta |
| Textures | `make pak` (`tools/ps2conv`, C, on the PC; CONVERT.ELF on the PS2): each texture under `textures/` and `models/` with its own 256-colour palette (Wu's quantizer and k-means; 16 when that is exact or within 35 dB of the full-colour image) and its mipmaps, as a `.p8` in `ps2tex.pk3`; `tr_image.c` takes a mipmapped image's `.p8` before the original and uploads it with `glCompressedTexImage2D` (`GL_OES_compressed_paletted_texture`: T8 and a CLUT in GS memory, a byte a texel). `r_picmip 1` (128 x 128); without the pak (16 bits a texel) use `r_picmip 2`. The screen's pictures up to 256 a side, those that fill it (the menus' background, the levels' pictures while one loads) up to 512 and always with 256 colours (16 would band their shades), drawn from their finest level |
| Lighting | lightmaps (`r_vertexLight 0`) as brightness textures the GS multiplies by (`Cd * As`), the surface tinted by the vertex light's hue; overbright (`r_overBrightBits 1`) by the GS's 2x modulate |
| Game code | game, cgame and q3_ui built natively and linked in, each with its symbols made local but `vmMain`/`dllEntry` (`<module>_vmMain`); `Sys_LoadGameDll` returns them |
| Mods | a mod's directory beside baseq3 (`+set fs_game <dir>`, or the menu's MODS: Cross on a line loads it, the pad's arrows stay in the list), all its .pk3 read as the game's file system does; its own data made by `tools/ps2conv` for that directory alone (CONVERT.ELF makes every mod directory it finds beside baseq3 or demoq3 in the data directory, after the game's, each with its own stamp: `<dir>/ps2tex.pk3`, `ps2snd.pk3`, `ps2/<dir>/ps2tex.bin`, `ps2mdl.bin`; a mod's maps are not made): the game's file system takes the mod's .p8 and .adp over baseq3's, and the PS2 renderer looks for an image or a model in the mod's files first, then in baseq3's (chosen at each start of the renderer, so a change of mod in the menu takes the new one); a map's `.pmap` the mod's when it has one. The mods' game code is baseq3's, linked in (a mod's own QVMs are not run, `vm_* 0`) |
| Files | stdio on the IOP file server (`host:`), `code/ps2/ps2_file.c`; `fs_basepath host:` |
| Input | pad 0: d-pad arrows, sticks move/look, R1 attack, X jump (enter in the menus), O crouch (back in the menus and the console), square/triangle weapons, START menu, L3 + R3 (both sticks pressed) the counters on/off |
| Memory | maxsdk's virtual memory (`mx_vm_config` in `code/ps2/sys_ps2.c`), paged to the system's swap file: built into VM (an MXOS program, started by the kernel) the program's code, data and bss are in VM too, only maxsdk, libc and libgl (`MX_FAST_OBJS`) in core; `malloc` in up to 128 MiB: hunk 56 MiB, zone 16 MiB (`Q3_MEM` in the `Makefile`; ioquake3's 128 and 48 do not fit), sounds `com_soundMegs` as ioquake3; no core heap: libgl's pinned memory (what the GS reads by DMA: arenas, display lists, the textures' smaller levels) is taken from the frames as needed (the counters' `PIN GL` shows it: about 4.8 MB on q3dm7), the textures' two larger levels are pageable (drawn from the smaller ones while the pager brings them in); stack 1 MiB. In PCSX2 only on the EE interpreter (`PCSX2_EE=interp`) |
| Sound | the SPU2's voices (`s_ps2hw 1`, the default; `code/ps2/snd_ps2.c`): ioquake3's channels (who plays what, the volumes of each side, the looping sounds merged) go to maxsdk's sound channels (`mx/snd.h`, mxsnd on the IOP) once a frame, in place of the mixer. A sound is SPU ADPCM at its own rate, kept in pageable memory and copied into SPU RAM (1.8 MiB) when it first plays; the sounds used longest ago leave it when it is full. `make pak` makes `ps2snd.pk3` (`tools/ps2conv`): each `sound/` .wav as an `.adp`, taken before the .wav, so nothing is encoded on the PS2 (without it about 60 ms a second of sound, at load). The music is streamed as it is into mxsnd's PCM stream. `s_ps2hw 0`: ioquake3's mixer at 22050 Hz 16-bit stereo into that stream (`s_mixPreStep 0`, `s_mixahead 0.14`) |

Not done yet: cinematics (stubbed), network play; lightmap colour comes from
the vertex light.

## The PS2 renderer's video mode (`REN=ps2`)

`code/renderer_ps2` draws in the system's video mode (the shell's settings, `<mx/screen.h>`),
always by beam racing: a field's lines when interlaced (1080i 1920 x 540, 480i 640 x 224, 576i
640 x 256), all lines when progressive (480p 640 x 448, 720p 1280 x 720), as wide as the mode's
area but not wider than 1920 (1080 lines), 1280 (720p) or 720 (the others). The game draws in
1080 lines as wide as the TV's shape (`r_availableModes`: 16:9 1920x1080, 4:3 about 1440x1080),
so the view and the menus keep their shape. The half width for a time under load (`r_ps2width 0`)
only at 1280 wide and more.

## Video modes: 1080i, beam racing, 24-bit colour

Setup, System, Graphics sets them; Apply restarts the renderer (`vid_restart`), whose
`GLimp_Init` sets the mode (`code/ps2/ps2_glimp.c`):

- Resolution: the TV's mode or 1920x1080 (`r_availableModes`): 1080i for `r_mode -1`,
  `r_customheight 1080`. Without beam racing 1080i is 640 x 540 stretched to the screen.
- Beam Racing (in the GL Driver's place, `r_ps2beam`; libgl's `MXGL_BEAM`): one buffer of
  a field's lines, drawn in strips just ahead of the beam every field. In the TV's mode it
  leaves 3.6 MiB of GS memory for textures (without: 1.8, PAL 1.5); at most a frame a
  field (60, PAL 50); 3 MiB more of pinned memory while it is on (the records are 512
  KB, `MXGL_REC_BYTES` in the `Makefile`: a frame's stream is up to ~350 KB). `glReadPixels`
  gives zeros then (flares, `r_flares`, are off by default).
- Color Depth 32 bit (`r_colorbits 32`, `MXGL_RGB24`): 24-bit colour, with beam racing in
  the TV's mode (3.3 MiB for textures); otherwise 16-bit, dithered.
- Colored Light (`r_ps2colorlight`, on by default): the lightmaps in 8 bits a channel, their
  stage drawn a channel at a time (libgl's `mxgl_color_light`: three passes, three times
  their GS memory); no stage takes the vertex light's hue then. Off, and with beam racing:
  their brightness, the stage under them tinted with the vertex light's hue (`tr_shade.c`).
- Texture quality (`r_ps2texquality -1`, libgl's `MXGL_TEX_AUTO`; 0, 1, 2: that many levels
  always; `r_ps2texlimits 120 80 30`): full while the textures a frame uses fit 120% of GS
  memory; above that a level less for the farthest and largest until 80%, back at 100%; the
  smaller levels drawn while the swap file is read.
