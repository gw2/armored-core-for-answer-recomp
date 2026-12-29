# Credits and notices

## The game

Armored Core: For Answer is the work of FromSoftware (published by Ubisoft in
North America); the name, the game's code and everything in it belong to their
owners. This project is not made by, approved by or connected to them. This
repository holds none of the game's code or files (see `.gitignore`): you build
it from your own copy of the disc. The recompiled code is made on your PC and
never leaves it.

The menu scripts in `acfa/src/acfa_scripts.cpp` and the layouts in
`acfa/src/acfa_menu_patch.cpp` are the port's own additions. At launch they are
put into copies of the game's menu archives in the player's cache folder; the
game's own scripts and layouts are not in this repository.

## What the port is built on

- **[ReXGlue SDK](https://github.com/rexglue/rexglue-sdk)** (v0.10.1), copyright (c) 2026
  Tom Clay, BSD 3-clause licence. It is the recompiler (`rexglue codegen`) and the runtime
  this port links against. Its licence says portions are derived from the
  **[Xenia](https://xenia.jp)** project, copyright (c) 2022 Ben Vanik and Xenia project
  contributors. The SDK is not part of this repository: you download it yourself. What it
  brings along has its own licences, kept in the SDK's `licenses` folder and in its source
  tree. Among them: SDL3 (zlib), Dear ImGui (MIT), {fmt} (MIT), FFmpeg's libavcodec and
  libavutil (LGPL), Tracy, mspack, utf8cpp and the DirectX Shader Compiler.
- The host application in `acfa/src` uses the SDK's headers and classes (the app, hooks,
  ImGui drawer and logging).
- The host application began as a copy of the author's own
  **[Armored Core 4 port](https://github.com/gw2/armored-core-4-recomp)** and was then
  carried over to this game, file by file. None of that port's files are here.

## Tools and test scripts

- **[ViGEmBus](https://github.com/nefarius/ViGEmBus)** (BSD 3-clause, copyright (c)
  Nefarius Software Solutions e.U.) and its .NET client library
  **[Nefarius.ViGEm.Client](https://github.com/nefarius/ViGEm.NET)** (MIT, copyright (c)
  Nefarius Software Solutions e.U.): the virtual Xbox pads the test scripts use so the real
  keyboard and pad stay free. Not included.
- **[vJoy](https://github.com/shauleiz/vJoy)** (MIT, copyright (c) 2017 Shaul Eizikovich):
  the controller code recognises this virtual joystick so that it does not take a player's
  slot. Not included.
- **[Capstone](https://www.capstone-engine.org/)** (BSD 3-clause, copyright (c) 2013
  COSEINC): `tools/disasm.py` uses it to disassemble PowerPC. Not included
  (`pip install capstone`).
- File formats read by the tools in `tools/` (XDVDFS and STFS packages, the XEX2
  executable, XPR2 textures, BND3 archives, DRB layouts, FMG texts and others) were worked
  out from the community's public documentation and from the files themselves. The tools
  are written for this project.
- `tools/xtex.py` (texture untiling) uses the Xbox 360 GPU's 2D tiled address layout, long
  known from the XDK's `XGAddress2DTiledOffset`. It is published in the public-domain
  **[crunch](https://github.com/BinomialLLC/crunch)** library (`inc/crn_decomp.h`) and is
  also used by **[Xenia](https://github.com/xenia-project/xenia)** (BSD licence,
  copyright (c) 2015 Ben Vanik).
- `tools/xex_unpack.ps1` needs the Xbox 360 retail XEX key, which this repository does not
  contain; you pass it in yourself.
- The secrets of ONLINE's connection (`tunnel_core.cpp`) rest on
  **[SipHash](https://www.aumasson.jp/siphash/siphash.pdf)** by Jean-Philippe Aumasson and Daniel J. Bernstein; the code
  is written for this project from their paper.

## Licences and what is shared

Nothing from the projects above is copied into this repository, except where a line above
says so; they are used from your own copies. If you give out a build of the port, the
licences of what is inside it apply to that build: the ReXGlue SDK's BSD 3-clause licence
and its Xenia notice, and the licences of the libraries the SDK links (see the SDK's
`licenses` folder), including FFmpeg's LGPL. A build also contains the recompiled game
code, which is the game's owners' and is not yours to give out.

## Downloaded when the game runs

Both can be switched off in `acfa.toml`, and neither file is in this repository.

- The controller mapping list, `gamecontrollerdb.txt`, from the community's
  **[SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB)** (zlib
  licence), fetched into the player's own folder when it is missing
  (`acfa_auto_controller_db`, `acfa_controller_db_url`).
- Regulations 1.30 and 1.40, the console's regulation save as the Internet Archive has it
  (item `armored-core-for-answer-dlc`), fetched into the player's own folder when only the
  disc's are present (`acfa_auto_regulations`, `acfa_regulations_url`). The regulation files
  belong to the game's owners.

## This project

Written by GW2 with the help of Claude (Anthropic). Copyright (C) 2026 GW2.

The project's own files are free software: you can redistribute them and change them under
the terms of the GNU General Public License as published by the Free Software Foundation,
version 3 or (at your option) any later version. They come without any warranty. The text
of the licence is in [LICENSE](LICENSE).

The licence is for the project's own files only. It gives no rights to the game, nor to the
code that is recompiled from it on your PC.
