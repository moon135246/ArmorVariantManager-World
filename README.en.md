# Armor Variant Manager for Monster Hunter: World / Iceborne

[简体中文](README.md) · **English** · [User guide](发布/UserGuide.en.md)

**[Download v2.2.2](https://github.com/moon135246/ArmorVariantManager-World/releases/latest)** · [Installation](#installation) · [For mod authors](#for-mod-authors) · [Troubleshooting](#troubleshooting)

Armor Variant Manager (AVM) lets you switch between looks for an armor mod without leaving the game. Hide or show individual meshes, adjust shape keys, and save the result as a preset. Choose a preset by hand, bind several groups to one key, or switch automatically when you draw your weapon or lose health.

This World edition uses a native DLL built for MT Framework. For Wilds and Rise, see [ArmorVariantManager](https://github.com/Monkeysama/ArmorVariantManager).

Tested on Windows x64 with the Steam version of World 15.23.00 (build 421810), Stracker's Loader and DirectX 11 and 12.

**Settings → DX12 upload buffer** appears once AVM confirms the game is running in DX12. It provides more upload space for large outfit changes. DX11 keeps your selection and hides the section. The default is Off (stock 192 MiB). Choose Auto (up to 512 MiB) or a manual size, restart the game, then check **Actual**. If you use both plugins, update both. AVM works on its own and shares this setting with compatible versions of World Makeover. The experimental 1024 MiB option requires confirmation and uses an extra 832 MiB. Faster loading has not been confirmed. Some MHWSS / FSR sessions reported errors on exit. The cause is unconfirmed. Keep the default capacity for normal use. The 1024 MiB option is experimental.

## Installation

1. Install a version of Stracker's Loader that supports your game build.
2. Close the game. If you're upgrading, back up `nativePC/plugins/WorldDiff`. Keep `Settings.cfg`, `Language.cfg`, your presets and templates, and any edits to `更新日志.md`.
3. Under [Releases → Assets](https://github.com/moon135246/ArmorVariantManager-World/releases/latest), download `ArmorVariantManager-World-v2.2.2.zip`. The automatic **Source code** archives contain source files only.
4. Extract the ZIP and merge its `nativePC` folder into the folder containing `MonsterHunterWorld.exe`. Check that the plugin is at `nativePC/plugins/WorldDiff.dll`.
5. Launch the game through Steam and press **F9** or **Home**. If you use [World Plugin Hub](https://github.com/moon135246/WorldPluginHub), select **Armor Variant Manager** (差分管理器) in the Hub directory. If you've changed the hotkey, use your own binding.

**Switch to English.** The standalone panel starts in Chinese. Click **English** next to the globe in the upper right. The button then reads **中文**. If your Hub supports language switching, use its language button instead. AVM hides its own button and follows the Hub immediately. On older Hubs or if language binding fails, AVM keeps its own switch.

The standalone preference lives in `WorldDiff/Language.cfg`, separate from the Hub preference. Switching languages keeps your page and edits in place. Group names, preset names and notes stay as you wrote them.

The standard package includes no Chinese fonts. AVM uses local fonts, preferring Microsoft YaHei. If Chinese is unavailable, AVM temporarily uses English and preserves both language preferences. Install the [optional offline Chinese fonts](docs/OPTIONAL_FONTS.md) and restart the game to restore Chinese support.

### What else do I need?

| Feature | Requirements |
| --- | --- |
| Mesh visibility, presets, shortcuts and conditions | AVM and Stracker's Loader |
| A shared menu for multiple plugins | [World Plugin Hub](https://github.com/moon135246/WorldPluginHub) is optional. If registration fails, AVM opens its standalone panel. |
| Shape keys | Wear a mod with shape keys and install [World ShapeKeySystem](https://github.com/moon135246/ShapeKeySystem-World) (SKS) with ABI 1 support. The original 1.0.3 release lacks that interface. |
| Extended physics bones on hunter armor | Built in. Physics works before you open the panel or create a preset. If you already have `MHWI-PartPhysics.dll`, AVM leaves physics to it. |

On first launch, AVM creates `nativePC/plugins/WorldDiff/Settings.cfg` for your personal settings. With a compatible SKS, **Shape keys → More → Preferred scale** syncs in both directions and SKS saves the choice. With the official SKS 1.2.3 release, AVM still uses `WorldDiff/ShapeScale.cfg`. Keep that file when reinstalling. The `nativePC` folder also installs `WorldDiff/THIRD_PARTY_NOTICES.md` and the accompanying `licenses` folder.

## Using presets

Open **Parts & materials**. AVM follows the armor your hunter actually wears, including layered armor. Select a group, then click a preset to apply it. While the hunter is unavailable or changing outfits, you can still switch tabs, browse settings, select parts and search. The page fills in when the armor loads.

**Use a shared preset.** Put the author's `.wdp` file in `nativePC/plugins/WorldDiff/Templates`. Click **Find**, select a template with the mouse or ↑ / ↓, then click **Apply preset** in the lower right. **Auto-find** can pick a unique, high-confidence match.

**Create your own.** Change visibility or shape key values, enter a preset name and click **Save new**. AVM keeps all named presets for one armor set in `WorldDiff/Presets/<armor-id>.wdp`. Editing a set leaves the shared template untouched. Browsing or equipping an unconfigured set alone creates no file.

### Combine visibility and shape keys

1. In **Parts & materials**, click **New group** or use **Members** on an existing group.
2. Select materials, shape keys, or both. Review the selection in the middle column and confirm.
3. A group with only shape keys opens **Free adjustment**. In a mixed group, switch between **Visibility** and **Shape keys** on the right. Save both in one preset.

For example, a *Jacket* group can have *Open* and *Closed* presets. Each can show a different mesh and adjust the fit at the same time. AVM stores the group members, choices and weights in the armor's `.wdp`. SKS finds and drives the keys. You can share this setup in one file without a separate SKS `.wsk` preset.

By default, **Free adjustment** links relative keys with the same name on the same set. The main slider adjusts all linked meshes. Expand the entry to override individual meshes. Older presets retain their per-mesh values. Both the main list and the member picker show **Uncategorized** keys. Only **Face** and **Expression** start hidden. Filters change the list view only.

Files with shape key members use WDP 151 and need a version of AVM that supports shared groups. Older WDP files and existing SKS bindings still work. If you return to 2.0.2, restore your old presets. See [Shape key integration](发布/nativePC/plugins/WorldDiff/ShapeKeys.en.md).

### Switch several groups with one shortcut

1. Save at least one preset in each group you want to use. Open **Preset shortcuts** and click **New**.
2. Name the shortcut. **Add group** adds the first available group missing from the list, starting with **Main**. Use the arrow to choose a specific group. Pick a target preset for each.
3. Click **Record**, press the keys, then click **Create**. You can also save without a binding and add one later.
4. Turn off **Enable conditions** before turning on **Enable preset shortcuts**. Close the panel and press the shortcut once. Groups outside the shortcut keep their current selections.

Selecting a shortcut on the left previews it. Compare each group's current and target presets on the right, then click **Apply** to switch. **Set default on selection** also updates the defaults when you apply. Use **Edit** and **Save changes** to revise a shortcut, or **Cancel** to discard edits.

### Panel controls and appearance

- **Ctrl+F9** pauses AVM control and restores the game's visibility. The standalone startup tip disappears after about nine seconds. Turn it off in **Settings → Show startup tip**. When Hub is loaded, the Hub controls startup tips.
- Change either Hub hotkey in the Hub settings, or remove the second one. AVM updates its settings and footer while keeping your standalone key, window size and startup preference. Only the unmodified Hub keys are reserved. **Ctrl+Home** and **Shift+F9** work with the defaults. Conflicting shortcuts pause until the conflict clears.
- **Settings → Theme** offers **Basic**, **Classic White** (the default), **Classic Black** and **Glass**. Upgrades preserve your theme.
- **Settings → Mesh dissolve** controls transitions on DX12 and DX11. The default is **Amber crystal** with a full transition of 0.9 seconds.
- **Height fix** at the bottom of **Parts & materials** adjusts how high the hunter stands. Mixed outfits use the height from the legs. Turning the fix off keeps the value. **Reset** enables the fix at 0 cm. Both settings travel with the armor file and exported templates.
- **Settings → Compatibility → Prioritize AVM over transformation plugins** is on by default. AVM controls visibility for matched armor. Turn it off to let `visual_controller_v5.dll` or MHWI-VisualControllerExtended 1.4.0 decide visibility for the meshes they control. AVM still handles the rest. See [compatibility details](docs/VISUAL_CONTROLLER_COMPATIBILITY.md).

## Troubleshooting

**I changed my armor mod and my presets disappeared.** AVM only lists the armor you're wearing. If the models no longer match, AVM keeps the old file and suspends its rules. Use **Rematch file**, find a template, or edit the new outfit and create groups and presets. Viewing the panel leaves the old file intact. The first save backs it up. If a file is unreadable, check it or import a valid template.

**AVM reports a save conflict.** Use **Save draft as copy** to keep a separate copy of your edits. **Back up and reload** saves the draft and loads the disk version. If you've restored the file to its state before editing, use **Retry save**. Look in `WorldDiff/Backups/<armor-id>` for recovery copies.

**Where are my presets and backups?** Local edits go to `nativePC/plugins/WorldDiff/Presets`. Use **Export** to create a shareable file in `Templates`. Open **Settings → Restore backup** to recover an earlier version. AVM keeps the five most recent distinct versions per file.

**Why didn't my shortcut fire?** Check that shortcuts are enabled, conditions are off, the shortcut itself is enabled, and the armor matches. Hotkeys pause while the panel is open, during text entry or outfit changes, when the game loses focus, on the save selection screen and while AVM is paused.

**Will this change another player's files?** All effects are local. Hunters wearing matching pieces use your local presets, with conditions evaluated for each hunter. NPCs registered by a compatible World Makeover build follow base presets. Both support DX12 and [DX11 mesh dissolves](docs/DISSOLVE.md). With matching MOD3 geometry and compatible materials, the effect clips inside triangles and adds a colored edge. Other materials retain coarser transitions. The panel always edits your own hunter.

**The loader says `[custom-name-color] 创建Hook失败`.** This message comes from the name color plugin. For an AVM startup issue, include the current session from `nativePC/plugins/WorldDiff104.log` and the exception code, faulting module and offset from the Windows Application event log.

See the [user guide](发布/UserGuide.en.md) for detailed instructions, file formats and migration.

## For mod authors

### Materials, meshes and groups

In **Parts & materials**, choose **By material** or **By mesh** and use the checkboxes to set visibility. AVM uses the MRL3 material order when it can read it. Drag entries to reorder them and right-click mesh names to add notes. AVM leaves the MOD3 and MRL3 files unchanged.

A regular group owns its members. **Main** keeps ungrouped items. Global groups can overlap and add hide rules. Each group can have its own named presets and default. Drag groups and presets to reorder them.

### Conditions

In **Conditions**, select a condition on the left and assign a group and preset to each state on the right. The base preset returns when the condition ends.

- **Single** uses the condition type selected on the left for the current armor.
- **Parallel** runs the checked types together. Lower numbers take priority. **View** lets you edit a type without changing its priority or enabling it.

For a custom rule, open **Conditions → Custom rules → New rule**. Build an expression from the menus or enter `drawn && hp <= 50`. This matches a hunter with a drawn weapon and no more than 50% health. Choose a group and target preset, then click **Save rule**. **Latch** keeps the result until reset. See [custom conditions](发布/nativePC/plugins/WorldDiff/CustomConditions.en.md).

AVM checks the equipped local MOD3 models when you open the panel. It recognizes basic sheathe/draw IDs 30–31 and Spirit Gauge/Insect Glaive extract IDs 32–35. You can also select advanced rules by ID. AVM reads `nativePC/plugins/MHWI-VisualControllerExtended.ini` without modifying it. When the file is absent, it offers the built-in 1.4.0 rules.

For selected advanced IDs, AVM generates show and hide presets. **Append & enable** keeps existing groups. **Update managed rules** refreshes selected IDs. **Replace & enable** backs up and rebuilds the entire preset file for this armor.

While automatic conditions are active, you can temporarily preview a group preset. Automatic selection resumes when the group's active condition changes or you click **Resume rules**. Manual and generated rules share **Other weapons**. Older presets missing that condition can use existing base-state bindings, with the group's original default preferred when available.

Custom conditions and advanced IDs require WDP 149 or later. Back up your presets before downgrading.

### Share a template

Click **Export** and share the resulting `.wdp`. Players put it in `Templates` and match it to the equipped armor. Their edits stay in their local armor file.

Check matches again after exporting a model. Missing MRL3 files, retopology or meshes with indistinguishable geometry can prevent AVM from recovering the original order or matching each mesh to its previous role.

## Release highlights

- **2.2.2** Added negative and above-one shape weights, automatic per-slider ranges and a saved scale that compatible SKS builds can share.
- **2.2.1** Kept matching preset rules when meshes are added or removed, removed the unmatched mesh notice and fixed a visibility issue across parts sharing a material.
- **2.2.0** Added three DX11 dissolve styles and a DX12 upload buffer setting, improved NPC visibility during gear changes and moved Chinese fonts to an optional download.
- **2.1.2** Added English and Chinese switching and in-game English armor names. Fixed crashes opening the Hub page alongside certain plugins.
- **2.1.1** Made uncategorized shape keys visible by default and improved Hub and mesh dissolve compatibility with upscalers.
- **2.1.0** Unified groups and presets for visibility and shape keys. Conditions and shortcuts have their own pages. The main panel stays available without a detected hunter.
- **2.0.2** Improved physics for mixed outfits, headgear and separate hairstyles. Fixed NPC shape keys briefly resetting on outfit changes and supported equipment keys on NPCs without their original face.
- **2.0.1** Added built-in hunter armor physics support and compatibility with existing MHWI-PartPhysics installations.
- **2.0.0** Added free shape key adjustment, combinations and mixed presets. Improved preset synchronization and dissolves for matching hunters and NPCs.

<details>
<summary>Versions 1.2.0 through 1.4.9</summary>

- **1.4.9** Added advanced transformation imports, per-ID updates and custom rules. Restored the standalone startup tip.
- **1.4.8** Added World Plugin Hub integration and conflict checks for both Hub keys. Removed the loading notification.
- **1.4.7** Improved outfit detection, preset management and multiplayer performance.
- **1.4.6** Fixed detection getting stuck after changes to mixed outfits.
- **1.4.5** Improved preset previews, Other weapons rules and parallel priorities.
- **1.4.4** Added preset generation for basic transformation mods.
- **1.4.3** Fixed a possible DX12 startup crash during mesh dissolve initialization.
- **1.4.2** Allowed edits, groups and new presets after a mismatch. The first save backs up the old file.
- **1.4.1** Added height correction per armor set and sequential group selection in shortcuts.
- **1.4.0** Added three mesh dissolve styles, direct mesh toggles and mid-transition reversal.
- **1.3.3** Improved shortcut creation, editing, previews and switching. Aligned sidebar controls.
- **1.3.2** Added AVM priority over transformation plugins, enabled by default. Handled visibility overrides, virtual calls and late loading for basic and advanced plugins.
- **1.3.1** Improved MHWSS and DX12 proxy device and queue support, error cleanup and swap chain recreation. Changelog text wraps by character in Chinese and prefers whole words in English.
- **1.3.0** Prioritized material names for matching across geometry and part changes. Added F9 and Home defaults, single custom panel keys and conflict checks.
- **1.2.7** Added selection and confirmation when overwriting templates. Fixed shrinking shortcut target fields.
- **1.2.6** Remembered window sizes across resolutions, adjusted spacing in three themes and preferred the system Microsoft YaHei font.
- **1.2.5** Added Glass, made Classic White the default and introduced explicit template selection before applying in all four themes.
- **1.2.4** Added Classic Black for the panel, startup tip and preset dialogs.
- **1.2.3** Added Classic White alongside Basic.
- **1.2.2** Added preset shortcuts as an alternative to automatic conditions. Simplified tabs and author information.
- **1.2.1** Added the startup tip toggle and an editable changelog.
- **1.2.0** Refined highlights and input fields.

</details>

The [full changelog](CHANGELOG.md) (Chinese) starts at **1.0.2**. Earlier experiments are outside the public history.

## Credits

- [Mi1ice / MHWI-VisualControllerExtended](https://github.com/Mi1ice/MHWI-VisualControllerExtended) informed parts of the transformation code, player state reading and condition evaluation.
- [Monkeysama / ArmorVariantManager](https://github.com/Monkeysama/ArmorVariantManager) for Wilds and Rise inspired the group, preset and interaction design.
- Thanks to Dear ImGui, SafetyHook, Zydis/Zycore and the contributors of game state layouts and compatibility research. See [third-party notices](THIRD_PARTY_NOTICES.md).

## Development and feedback

[Building and testing](docs/BUILD.md) · [Architecture](docs/ARCHITECTURE.md) · [Validation and known limits](docs/VALIDATION.md) · [Version history](docs/HISTORY.md) · [License status](LICENSE_STATUS.md)

When reporting an issue, include your game and plugin versions, steps to reproduce, and whether it affected your hunter or a teammate. The validation notes describe multiplayer coverage and its limits.

The project's original code and documentation are licensed under [GPL-3.0-only](LICENSE). Third-party code and fonts retain their respective licenses. See [license status](LICENSE_STATUS.md).
