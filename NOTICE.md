# Notice, license and attribution

## License

This project is free software under the **GNU General Public License, version 3** (GPL-3.0-only). The full text is
in [LICENSE](LICENSE). It has to be GPL-3.0: the port is a modified version of bejeweled3-nx, which is GPL-3.0, and the
GPL requires derived works to stay under the same license.

Parts that come from the ReXGlue SDK keep their BSD-3-Clause license
([licenses/ReXGlue-SDK-BSD-3-Clause.txt](licenses/ReXGlue-SDK-BSD-3-Clause.txt)). The upstream project's own
third-party notices are kept in
[licenses/bejeweled3-nx_THIRD_PARTY_NOTICES.md](licenses/bejeweled3-nx_THIRD_PARTY_NOTICES.md) and still apply to
everything this port is built on.

Copyright (C) 2026 creeperhat4-del (the Vita port: everything under `port/`, the README and the documentation)

Copyright of the upstream code stays with its authors, as listed below and in the upstream notices.

## Additional terms (GPL-3.0 section 7)

As allowed by section 7(b) and 7(c) of the GPL-3.0, the following terms apply to this project and to every copy or
modified version of it:

1. **Keep the attribution.** Anyone who conveys this project or a work based on it, in source or binary form
   (including a VPK), must keep this NOTICE file, the copyright lines above and the credits below, and must state
   clearly in the release (its README or release notes, and any page where it is offered) that the work is based on
   "Bejeweled 3 Xbox 360 Vita port by creeperhat4-del", with a link to the original repository.
2. **Mark modified versions.** A modified version must be marked as changed from the original, and must not be
   presented as the original or as the work of the original authors.

These terms do not restrict anything the GPL-3.0 itself allows; they only require the notices and attributions the
GPL-3.0 lets authors require.

## What this means in practice

- You may use, study, change and share this project, including for your own ports.
- If you share it or anything built from it, you must also share the complete corresponding source under GPL-3.0,
  keep the license and these notices, and credit the original work as described above.
- Re-uploading this work, or a VPK built from it, without its source code, without the license or with the credits
  removed is a violation of the license and of copyright. The copyright holders may act on it (for example with a
  takedown notice to the host).

## Credits

| Project | Author(s) | License |
|---|---|---|
| [bejeweled3-nx](https://github.com/ChanseyIsTheBest/bejeweled3-nx), the Nintendo Switch port this port is built on | NebadasSwifty, ChanseyIsTheBest and the contributors listed in its notices | GPL-3.0 |
| [peggle1-nx](https://github.com/ChanseyIsTheBest/peggle1-nx), [peggle2-nx](https://github.com/ChanseyIsTheBest/peggle2-nx) and the other ReXGlue Switch ports bejeweled3-nx is made from | ChanseyIsTheBest | GPL-3.0 |
| [NFSMW Recompiled](https://github.com/madelrandel-blip/NFSMW-Recompiled) | madelrandel-blip | GPL-3.0 |
| [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) | Tom Clay, with portions from [Xenia](https://xenia.jp) (Ben Vanik and contributors) | BSD-3-Clause |
| Horizon layer of the SDK and scripts | StevenSND | BSD-3-Clause / GPL-3.0 |
| [reNut](https://github.com/masterspike52/reNut) | masterspike52 | no license file; its author allows non-commercial forks that mention the reNut repository (see its README). Used in the version of ChanseyIsTheBest's Switch ports, published under GPL-3.0 with the author's permission |
| [plume](https://github.com/renderbag/plume) | renderbag and contributors | MIT |
| [XenosRecomp](https://github.com/hedge-dev/XenosRecomp) | hedge-dev and contributors | MIT |
| [VitaSDK](https://vitasdk.org) | the VitaSDK contributors | various (toolchain, not bundled) |
| [kubridge](https://github.com/bythos14/kubridge) | bythos14 | its own terms (a plugin you install yourself, not bundled) |
| [vitaShaRK](https://github.com/Rinnegatamante/vitaShaRK) | Rinnegatamante | LGPL-3.0 |
| [SceShaccCgExt](https://github.com/bythos14/SceShaccCgExt) | bythos14 | LGPL-2.1 |
| [FFmpeg](https://ffmpeg.org) (libavcodec, libavutil) | the FFmpeg developers | LGPL-2.1-or-later |
| [libmspack](https://www.cabextract.org.uk/libmspack/) | Stuart Caie | LGPL-2.1 |
| [libxmp](https://github.com/libxmp/libxmp) (plays the game's music) | Claudio Matsuoka, Hipolito Carraro Jr and the libxmp contributors | MIT |

## Trademarks and game content

Bejeweled and PopCap are trademarks of Electronic Arts Inc. PlayStation and PS Vita are trademarks of Sony
Interactive Entertainment Inc. Xbox and Xbox 360 are trademarks of Microsoft Corporation. This project is not
affiliated with, endorsed by or sponsored by any of them.

This repository contains no game executable, decrypted or not, no code generated from it, no game data files and no Sony
firmware modules. Two things in it are derived from the game: the LiveArea pictures in `port/vita/sce_sys/`, composed
from its art, and `port/vita/vita_shaders.pack`, a translation of the game's 28 small shaders.

The GPL-3.0 covers only the port's code. The game itself and the two things above are not covered by it and remain the
property of their owners; you need your own legally obtained copy of the game.

## License texts

The license texts of all the libraries in the program, among them vitaShaRK (LGPL-3.0), SceShaccCgExt (LGPL-2.1), FFmpeg
(LGPL-2.1-or-later) and libmspack (LGPL-2.1), are in
[port/vita/licenses/LICENSES.txt](port/vita/licenses/LICENSES.txt). The same file is in the VPK. The sources are fetched
by `build.sh`, so you can build the program with your own versions of these libraries.
