# Third-party notices

WorldDiff (ArmorVariantManager-World) · Copyright (c) 2026 明月别枝(moon)

The original project code and documentation are licensed under the GNU General Public License, version 3 only (GPL-3.0-only). The components listed below retain their own licenses.

## Extract timer layout verification

The three MHW extract timer offsets were independently checked against HunterPie's
`MHWInsectGlaiveStructure` definition:
https://github.com/HunterPie/HunterPie/blob/main/HunterPie.Integrations/Datasources/MonsterHunterWorld/Definitions/MHWInsectGlaiveStructure.cs

WorldDiff uses its own guarded reader and light-count evaluator. No
HunterPie source implementation or binary is included.

The independent Charge Blade and Switch Axe buff timers used for enhanced-state detection and comparison of
live form samples were also checked against HunterPie's definitions:

- https://github.com/HunterPie/HunterPie/blob/main/HunterPie.Integrations/Datasources/MonsterHunterWorld/Definitions/MHWChargeBladeStructure.cs
- https://github.com/HunterPie/HunterPie/blob/main/HunterPie.Integrations/Datasources/MonsterHunterWorld/Definitions/MHWSwitchAxeStructure.cs
- https://github.com/HunterPie/HunterPie/blob/main/HunterPie.Integrations/Datasources/MonsterHunterWorld/Definitions/MHWSwitchAxeSlamStructure.cs
- https://github.com/HunterPie/HunterPie/blob/main/HunterPie/Address/MonsterHunterWorld.421810.map

Bow current charge (0x23B4), Hammer charge (0x235C), and the sword/axe form byte
(0x20E2) were established with our own read-only live captures for Steam build
421810. The buff timers above are not used as a substitute for the form flag.

Power-axe activity is read from the separate abnormality object. The independent
active flag is checked because its timer can retain a positive value while inactive.
All enhanced-state reads use our own guarded reader and were checked against user-
performed live actions; no HunterPie implementation is distributed.

This plugin includes Dear ImGui, SafetyHook, and the Zydis/Zycore disassembler distribution used by SafetyHook.

The original license texts are distributed in `licenses/ImGui-LICENSE.txt`, `licenses/LICENSE.SafetyHook`, and `licenses/LICENSE.Zydis`. Source copies are retained under the workspace's `third_party` directory.

## MHWI-VisualControllerExtended 1.4.0

Upstream repository: https://github.com/Mi1ice/MHWI-VisualControllerExtended

WorldDiff uses the read-only state layout and condition semantics described by
MHWI-VisualControllerExtended 1.4.0. Its built-in visibility table is adapted from
the 49 enabled rules in the 1.4.0 configuration. WorldDiff implements its own
reader, expression evaluator, preset generation and visibility decisions. The
sheathed and drawn states were checked against recorded motion values.

Copyright (c) 2026 MHWI-VisualControllerExtended contributors.

The original MIT license is preserved in `licenses/MHWI-VisualControllerExtended-LICENSE.txt`.
The reference's attribution chain is retained verbatim in
`licenses/MHWI-VisualControllerExtended-THIRD_PARTY_NOTICES.md`.

## mhw-toolkit compatibility data

Player and weapon compatibility information in the reference was adapted, through
WeaponSoundEnhance, from mhw-toolkit and modified by the reference project. WorldDiff further
uses this information for read-only state collection. No toolkit chat or loader implementation
is included.

Copyright 2024 Eigeen.

Licensed under the Apache License, Version 2.0. The complete license and upstream copyright
notice are preserved in `licenses/MHW_TOOLKIT_LICENSE.txt`. See also the retained reference
notices for WeaponSoundEnhance's MIT attribution and upstream source revisions.
# 装备中文名称索引

简体中文防具系列名称读取自用户运行的 Monster Hunter: World（build 421810）。模型编号清单由用户提供；模型与系列 ID 的关系参照本机“怪物猎人世界数据表15.10.00简中_by冰块&Jodo.xlsx”的防具表，并与当前游戏系列文本对应。Monster Hunter 与装备名称属于各自权利人。

## Noto Sans SC

WorldDiff embeds the unmodified Regular and Bold fonts from Noto Sans SC 2.004.
Copyright © 2014–2021 Adobe (http://www.adobe.com/). Distributed under the SIL Open Font License 1.1.
Source: https://github.com/notofonts/noto-cjk/tree/523d033d6cb47f4a80c58a35753646f5c3608a78/Sans/SubsetOTF/SC
License: `licenses/NotoSansSC-OFL.txt`.

## World ShapeKeySystem

The optional integration uses the Win64 ABI 1 declaration from [World ShapeKeySystem](https://github.com/moon135246/ShapeKeySystem-World/blob/9da8720/sdk/WorldShapeKeys.h). Copyright (c) 2026 明月别枝(moon). The MIT license is included in `licenses/WorldShapeKeys.txt`. The plugin itself is distributed separately.

## Zstandard 1.5.7

WorldDiff uses [Zstandard](https://github.com/facebook/zstd/tree/v1.5.7) to store the complete Noto Sans SC fonts losslessly.

BSD License

For Zstandard software

Copyright (c) Meta Platforms, Inc. and affiliates. All rights reserved.

Redistribution and use in source and binary forms, with or without modification,
are permitted provided that the following conditions are met:

 * Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer.

 * Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

 * Neither the name Facebook, nor Meta, nor the names of its contributors may
   be used to endorse or promote products derived from this software without
   specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR
ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON
ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
