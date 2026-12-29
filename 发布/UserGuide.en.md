# Armor Variant Manager · World 2.2.0 user guide

[简体中文](使用说明.md) · **English** · [Back to the README](../README.en.md)

[Getting started](#getting-started) · [Presets and shape keys](#presets-and-shape-keys) · [Shortcuts](#preset-shortcuts) · [Conditions](#conditions-and-transformations) · [Sharing](#finding-and-sharing-templates) · [Recovery](#backups-and-recovery) · [Upgrading](#upgrading-and-migrating-older-files)

## Getting started

### Install or update

Armor Variant Manager (AVM) runs inside the Steam edition of Monster Hunter: World / Iceborne, version 15.23.00, through Stracker's Loader.

1. Exit the game. Before upgrading, back up `nativePC/plugins/WorldDiff.dll` and the entire `nativePC/plugins/WorldDiff` folder, including any edits to the changelog.
2. Install Stracker's Loader for your game version. Download the installation ZIP from [Releases](https://github.com/moon135246/ArmorVariantManager-World/releases/latest).
3. Extract the ZIP and merge `nativePC` into the folder containing `MonsterHunterWorld.exe`. Keep the included `WorldDiff/THIRD_PARTY_NOTICES.md` and `WorldDiff/licenses` together with the plugin.
4. Launch the game through Steam. AVM creates `nativePC/plugins/WorldDiff/Settings.cfg` on first launch. Keep it when reinstalling to retain your preferences.

The DX12 upload buffer setting appears only on DX12. It defaults to 192 MiB. AVM and compatible versions of World Makeover share this setting. Auto selects up to 512 MiB based on RAM and GPU budgets. Manual sizes are also available. Update both plugins if you use both, then restart the game to check the actual capacity. Some MHWSS / FSR sessions reported errors on exit. The cause is unconfirmed. Keep the default capacity for normal use. The 1024 MiB option is experimental.

The installation ZIP excludes personal settings, presets, game assets and World Plugin Hub. You can use a `.wdp` preset supplied by the armor mod author or make your own.

**Armor physics works automatically.** An outfit with extended physics bones needs no extra setup, panel or preset. If you have `MHWI-PartPhysics.dll` installed, AVM defers to it.

### Open the panel and switch languages

| Setup | Open AVM | Change the language |
| --- | --- | --- |
| Standalone | Press **F9** or **Home**. If you assigned a custom panel key, use that key. | Click **English** next to the globe in the upper right. Click **中文** to switch back. |
| [World Plugin Hub](https://github.com/moon135246/WorldPluginHub) 0.4.0 or later | Press **Home** or **F9** on its own. Choose **Armor Variant Manager** (差分管理器) in the directory. | Use the Hub language button when available. AVM follows it and hides its own button. |
| Hub before 0.4.0 | Use the Hub's single key, **F10** by default. | When the Hub lacks language support, use AVM's language button. |

The standalone panel starts in Chinese. Its preference is stored separately in `WorldDiff/Language.cfg`. If language binding fails, AVM keeps its own switch. Group names, presets, expressions and notes keep their original text.

In the Hub settings, you can rebind either key, remove the second one or restore the defaults. The AVM footer and settings update immediately. The page fits the Hub window and keeps your theme, scale and presets. If the Hub is missing or registration fails, the standalone panel uses your saved controls. **Open the panel on startup** and the saved panel dimensions apply only in standalone mode.

In standalone mode, the upper-left startup tip shows the version, panel hotkey and **Ctrl+F9**. It disappears after about nine seconds or when you open the panel. Turn it off in **Settings → Show startup tip**. With the Hub loaded, the platform alone controls tips.

**Ctrl+F9** pauses AVM control and restores the game's visibility in either mode.

## Presets and shape keys

### Make a preset

1. Equip the appearance you want to edit. Open **Parts & materials**. Choose **Main** for ungrouped items or click **New group**.
2. For a new group, select materials, shape keys, or both. Check the middle column and confirm. To change an existing group, use **Members**.
3. Set visibility and shape weights. Type a preset name and click **Save new**. To update an existing preset, select it, make changes and click **Overwrite**.
4. Save another look in the same group. Click a preset to switch, or set one as the group's default. **Set default on selection** makes a new selection the default automatically.

For example, put the hood mesh and a hood adjustment key in a group named *Hood*. Save *Down* and *Up* with different visibility and weights. One preset selection can change both, and you can use either preset in a shortcut or condition.

### How groups interact

- **Main** manages ungrouped items. A material assigned to a regular group leaves Main.
- **Regular groups** have exclusive members, separate presets and their own defaults.
- **Global groups** can overlap other groups. Their hide rules stack. Global shape weights take priority. Groups of the same kind apply from top to bottom.

Drag a group, preset or mesh to reorder it. A floating card follows the pointer, a cyan dashed outline marks the drop position and nearby rows move aside. Drag near an edge to scroll. Drag out of the list or press **Esc** to cancel.

### Materials and individual meshes

Choose **By material** or **By mesh** and toggle the entries you want to show. AVM uses the material order from the matching MRL3 file when it can read it. Otherwise it uses MOD3 material slots. If a packed model has no accessible MRL3 file, the original MRL3 order may be unavailable.

Right-click a mesh name to add a note. **Reset order** preserves notes. AVM never writes to MOD3 or MRL3 files.

### Adjust shape keys

Install [World ShapeKeySystem](https://github.com/moon135246/ShapeKeySystem-World) (SKS) with ABI 1 support and equip a mod containing shape keys. The original SKS 1.0.3 lacks this interface. For NPCs missing the original face model, use a compatible SKS build, preferably **1.0.5 or later**, to drive independent equipment keys. Visibility, presets and conditions remain available without SKS.

A group containing only shape keys opens **Free adjustment** directly. A mixed group lets you switch between **Visibility** and **Shape keys** on the right. Save or overwrite once to store both.

Relative keys with the same name on one armor set share a slider by default. Expand the entry for individual mesh values. Existing per-mesh settings survive an upgrade. **Uncategorized** keys appear in both the main list and member picker. Use **Filter** to hide them or to show **Face** and **Expression**. Filters only affect which keys appear in the list.

Use **Control** to pin a value, including zero. **Release** gives up control of that slider. Releasing the shared value keeps individual mesh overrides.

AVM stores group membership and values in the armor's `.wdp` file. SKS identifies and drives the keys. New mixed presets need only the WDP when sharing. Older presets that refer to an SKS author's preset still need its `.wsk`. Files with shape key members use WDP 151. Keep a backup for use with earlier versions. See [Shape key integration](nativePC/plugins/WorldDiff/ShapeKeys.en.md).

## Preset shortcuts

Use **Preset shortcuts**, between **Conditions** and **Settings**, to apply several existing presets with one key.

### Create and apply a shortcut

1. Save the source presets first. In **Preset shortcuts**, click **New** on the left and give the shortcut a name.
2. Click **Add group** to fill the next missing group in list order, starting with **Main**. The arrow lets you pick a group directly. Main, regular groups and global groups can all participate.
3. Choose one preset per group. Each target starts with the group's current selection.
4. Click **Record** and press a key such as **L**. You can include **Ctrl**, **Shift** or **Alt**. **Esc** cancels recording. You can also leave the shortcut unbound and assign a key later.
5. Click **Create**. The list selects the new shortcut and shows its name and binding. Select any entry to preview the current and target presets for each group. Click **Apply** to switch.
6. Turn off **Enable conditions** on the Conditions page and turn on **Enable preset shortcuts**. Close the panel, focus the game and press the shortcut once.

The outfit stays selected after you release the key. Holding it does not repeat the action. Groups outside the shortcut keep their selections. Applying a shortcut respects **Set default on selection** and leaves preset definitions intact.

**Enable conditions** and **Enable preset shortcuts** are mutually exclusive. If the other mode is still enabled, AVM shows a reminder and keeps the current settings. Disabling conditions preserves the rules and each armor set's **Use for this armor** selection.

### Edit and share shortcuts

Click **Edit** to change the name, binding, enabled state or targets. Use **Save changes** to commit the edit or **Cancel** to discard it. Deleting a shortcut keeps the groups and presets it used.

AVM saves shortcuts in `Presets/<armor-id>.wdp`. They load with the armor, travel with exported templates and participate in model rematching. With mixed armor, one key can trigger a separate combination for each equipped set. Within a single armor file, each shortcut needs a unique binding. Deleting a referenced preset or group removes the link and pauses the affected shortcut. Review it before enabling it again.

### When a key does nothing

- AVM suspends physical shortcuts while the panel is open, a native text field is active, the game is out of focus, an outfit is changing, a save is being previewed or AVM is paused. It also recognizes the full chat window and the game's keyboard configuration screen. Release a held key and press it again after returning to gameplay.
- Reserved combinations include **Ctrl+F9**, **Esc**, **Enter** and **Alt+F4**. Standalone mode reserves the panel key and its modified combinations. Changing the panel key also checks for shortcut conflicts.
- With Hub, only the two keys pressed alone conflict. With the defaults you can bind **Ctrl+Home**, **Shift+F9** or **Alt+F9**. If you set the second Hub key to **K**, an existing **K** shortcut shows **Conflicts with Hub** and pauses. **Ctrl+K** remains available. Remove or change the Hub binding, then release and press **K** again. No new recording is necessary.

## Conditions and transformations

### Switch automatically at half health

1. Save two presets in one group, for example *Normal* and *Damaged*. Set *Normal* as the default.
2. Turn off **Enable preset shortcuts**. Open **Conditions**, check **Enable conditions** and **Use for this armor**, then choose **Single → Custom rules**.
3. Click **New rule**. Choose **Draw at half HP** in **Examples…**, use the menus to build a condition, or enter `drawn && hp <= 50`.
4. Under **Switch preset**, select the group and *Damaged*. Click **Save rule**. Use **Manage** if space is tight.

Draw your weapon at 50% health or less to see *Damaged*. Sheathe it or heal above 50% to return to *Normal*. **Latch** keeps the triggered result until reset. This works on an ordinary outfit without special mesh IDs or a transformation plugin. See [Custom conditions](nativePC/plugins/WorldDiff/CustomConditions.en.md) for more fields, examples and limits.

### Choose a mode

AVM offers ten condition types, including custom rules. In **Single**, select one type on the left. In **Parallel**, check the types you want to run together. Smaller priority numbers win. Use **View** to edit a rule without changing its priority or enabled state.

A temporary rule leaves the base preset definition and default intact. Since 1.4.5, you can preview a preset while conditions are on. Automatic control resumes when the group's active condition changes or you click **Resume rules**. Generated and manual rules can share **Other weapons**. Older files can fill missing bindings from their base states.

### Import rules from transformation mods

Equip the mod and open the panel. Under **Detect transformations**, review the IDs, parts and rules and select the entries you need. AVM recognizes IDs 30–31 for sheathing and drawing, and 32–35 for the Spirit Gauge and extracts. Advanced rules can be selected by ID.

AVM reads `nativePC/plugins/MHWI-VisualControllerExtended.ini` without changing it. If the file is missing, AVM offers the built-in 1.4.0 rules. Imported rules live in the armor WDP. For each ID, the first matching rule in rule-number order determines visibility. A rule can latch until reset.

| Action | What happens |
| --- | --- |
| **Create & enable** | Generate transformation presets and rules from the selection. |
| **Append & enable** | Keep existing groups, presets, manual hides and previously imported rules. Add the selected groups and conditions. |
| **Update managed rules** | After **Detect rules** or **Regenerate presets**, back up and refresh only the selected managed IDs. Handwritten conditions and personal presets stay in place. |
| **Replace & enable** | Back up and rebuild the entire preset file for the current armor. |

**Settings → Compatibility → Prioritize AVM over transformation plugins** is on by default. Keep it on to let AVM control matched armor even with the original plugin installed. Turn it off to let `visual_controller_v5.dll` or MHWI-VisualControllerExtended 1.4.0 control meshes they actually match. AVM still handles other meshes. The preference saves immediately and survives restarts. Pausing AVM restores the original visibility behavior.

## Appearance and controls

### Height and mesh transitions

**Height fix** sits at the bottom of **Parts & materials**. Use it if the hunter's feet sink into the ground. AVM saves the switch and height with the armor and includes them in exported templates. A mixed outfit uses the height of the armor supplying the leg appearance. Turning the fix off keeps the value. **Reset** turns it on at 0 cm.

On DX11 or DX12, toggle a mesh to fade it in or out. Click again during the transition to reverse it. **Settings → Mesh dissolve** is on by default with **Amber crystal** and a full transition of 0.9 seconds. **Silver glow**, **Amber crystal** and **Ink bloom** share the same duration. Upgrades preserve the selected style.

### Theme, window and text entry

Choose **Classic White**, **Classic Black**, **Glass** or **Basic** under **Settings → Theme**. New installations and older settings without a theme use Classic White. Existing choices are preserved.

In standalone mode, drag an edge or the lower-right corner to resize the panel. Releasing the mouse saves the width and height in pixels in `Settings.cfg` alongside the theme. Switching to a lower resolution fits the panel to the available area and can temporarily limit UI scale. Returning to a higher resolution allows the saved size to return.

Since 1.2.0, mesh names use the same rounded highlight as groups on hover, press and keyboard focus. Text fields keep their size and outline while editing. Native Unicode fields support input methods such as Chinese IMEs. The text area tracks the field position and UI scale. Press **Enter** to commit or **Esc** to cancel. Closing the panel restores game input.

## Which armor is active?

AVM follows the local hunter's visible models, including layered armor. A full set shows its name. A mixed outfit lists only the sets supplying the visible pieces. Other characters, separate preview models and old outfits on disk stay out of this list.

When you change outfits, AVM saves the previous set before loading the next. Equipping a set again reloads its file. If a write fails, AVM keeps the edits in memory, pauses switching the editing target and applying visibility overrides, and shows a notice.

With no matching file, the panel shows **No presets for this armor**. Equipping armor or browsing the panel alone creates no WDP. Edit the outfit or find a template to get started. If no hunter is detected, you can still change pages, use search or open **Settings** and **About**.

### Save selection screen

Since 1.1.8, AVM can show the hunter on the save selection screen. When a valid character appears, the panel indicates **Preview** and uses the equipped armor's existing base or default presets. Rules that need live health, weapon or action data begin in gameplay.

Returning to the main menu stops processing that preview. Entering the game switches to the active hunter. During normal gameplay AVM leaves the save selection interface and preview character alone. Preview and gameplay use the same armor WDP, templates and backups introduced in 1.1.7. There is no separate per-save preset file.

### Other hunters and NPCs

The panel and all edits belong to the local hunter. Multiplayer support arrived in 1.1.9. AVM checks all 16 player slots in gathering hubs and multiplayer quests and identifies the local hunter by the game's player reference. Teammates may occupy slots 5 or 6 even in a four-player quest.

- For each visible piece, AVM looks for a local `Presets/<armor-id>.wdp` and checks the model identity. Mixed armor can use several files. A missing or mismatched file leaves game visibility in place. AVM skips automatic template lookup, file creation and backups for teammates.
- A teammate wearing the same armor with the same model uses your base presets and manual selections. Conditions evaluate separately using each hunter's health, weapon and actions. AVM does not run a remote player's shortcut scheme.
- Each character has its own visibility mask even when models are shared. AVM discards cached state when someone leaves, changes armor, gets a new model instance or changes identity. Disabling control or pausing conditions also affects teammates.
- **Settings** shows how many teammates AVM found and matched. Compatible World Makeover NPCs use base presets. Matching hunters and NPCs support DX11 and DX12 mesh dissolves. All effects stay on your screen. AVM neither sends presets to teammates nor edits their files.

The game limits which remote values are available. Independent health changes have been observed. Coverage of weapon-specific buffs remains incomplete. Remote action IDs 0 and 65535 are treated as unavailable and cannot trigger sheathe, draw or action-range rules. Unknown conditions fall back to base visibility.

## Files and folders

All paths below are relative to `nativePC/plugins`.

```text
WorldDiff.dll                     Plugin
WorldDiff104.log                  Runtime log
WorldDiff/
  Settings.cfg                    Panel, keys, scale and detection settings
  Language.cfg                    Standalone language preference
  更新日志.md                     Editable changelog
  Presets/pl105_0000.wdp          Direwolf+ settings
  Presets/pl106_0000.wdp          Thermae settings after editing
  Templates/Mei_梅.wdp            Example shared template
  Backups/pl105_0000/*.wdp        Recovery history for Direwolf+
  Archive/Before117-*/            Originals from the first migration
```

The armor WDP holds groups, member lists, presets, defaults, shortcuts, conditions, manual mesh order and notes. `Settings.cfg` stores plugin preferences separately. The format version is inside the file, so the settings filename stays the same across upgrades.

## Finding and sharing templates

### Import a template

1. Put the shared `.wdp` in `nativePC/plugins/WorldDiff/Templates` and equip the target armor.
2. In **Parts & materials**, click **Find**. Each row shows a name and a match percentage. Click a row or select one with ↑ / ↓.
3. Click **Apply preset** in the lower right to import it, or **Cancel** to leave the selection unchanged. If you edited the outfit or switched armor during the search, run the search again.

For example, matching `Templates/Mei_梅.wdp` to Direwolf+ creates `Presets/pl105_0000.wdp`. Later changes go only to that armor file. The original template and other armor sets stay untouched.

### How AVM matches models

The match percentage is the number of shared material names divided by the number of distinct names across both models. **Auto-find** can apply a unique, high-confidence template with at least 95% name similarity. AVM checks each target separately before applying any rule.

- If a material name maps to just one mesh in each model, geometry counts, mesh numbers and armor parts may change.
- If several meshes share a material, AVM uses part, level of detail (LOD) and geometry to distinguish them.
- For several candidates or partial matches, use **Find**. Unresolved targets stay in the armor file and exported template for later matching. These files require 1.2.8 or later.

**Find on equip** looks for the equipped armor's own WDP. It does not automatically pick a loosely matching file from the template library.

### After replacing or exporting a model

For the same local armor, AVM checks material names and counts on each worn part. If a part only gains or only loses meshes, AVM can keep the visibility rules, groups, notes and order it can match. Missing or ambiguous targets stay inactive in the background. Their rules can resume when the matching model returns. Loading this change leaves the original WDP untouched.

If the entire preset is incompatible, AVM warns you, keeps the old file and suspends its rules. Choose one of these approaches.

- Use **Rematch file** to keep rules AVM can match with confidence. AVM keeps uncertain targets inactive.
- Use **Find** to import another template.
- Edit the new model directly. Parts, groups, new presets, conditions and shortcuts stay available. AVM backs up the old file before saving your first change. Opening the panel and switching tabs leave it alone.

Rematching also checks models used by sheathe/draw groups. Keep the old file if you intend to switch back to the original model. Retopology or identical mesh geometry can make a reliable match impossible. A damaged, unreadable file needs repair or a valid replacement template.

### Export your work

Click **Export** to write the current armor's complete setup to `Templates`. An existing template changes only if you explicitly export to that name and confirm the overwrite. Share the exported `.wdp`. Recipients can edit their own matched copies without changing your template.

## Backups and recovery

AVM keeps the five most recent distinct versions of each file. It takes a copy before an import, restore or reload, and before the first change to each armor file in a game session. Identical content does not consume another slot. Ordinary reads and outfit changes create no backups.

Manual imports preserve unsaved edits before replacing them. Template overwrites have their own history under `Backups/Template-<name>`. Backup timestamps use UTC.

Open **Settings → Restore backup** to recover an older version. Use **Reload armor file** to load the current file from disk. Both actions preserve a copy of the current content first.

### If another program changed the file

AVM pauses autosave and keeps your edits in memory. Resolve the warning before exiting the game.

| What you want | Action |
| --- | --- |
| Save a copy of the unsaved edits | **Save draft as copy** writes to `WorldDiff/Backups/<armor-id>`. |
| Use the external edit | **Back up and reload** preserves the draft first. If the file is still being written, is unreadable or has the wrong armor ID, AVM keeps the edits in memory. |
| Save after restoring the original disk file | **Retry save** after returning the disk file to the version from before your edits. |

You can also **Export** the edits before reloading the armor file or deliberately importing a template. A failed write leaves the edits in memory.

Each group can have up to 2,048 presets. AVM can read an older group with 2,049 entries, but you must reduce it before saving. An over-capacity draft can be saved as recovery text. It cannot be imported directly as a WDP.

## Changelog and settings

The **About** page lists the author, 明月别枝 (moon), and recent changes. Click **Edit changelog** to open `nativePC/plugins/WorldDiff/更新日志.md` in Notepad. Save it and click **Reload** to see the changes immediately. You can do this before a hunter loads.

Use UTF-8 for the file. It accepts plain text, level-two version headings and list items. For example, a short entry could look like this.

```text
## V2.0.0
- Save shape keys and mesh visibility in the same preset.
```

Keep entries brief and focus on changes players will notice. The English interface translates recognized built-in entries. Your own edits appear as written. An empty file shows an empty state. A missing file, invalid encoding or a file larger than 256 KB produces an explanation. AVM only reads the text. Back up personal edits before installing an update that includes the changelog.

## Upgrading and migrating older files

**Keep a copy of the old DLL, settings and presets together.** Restore the matching files if you downgrade. Upgrading alone does not rewrite an existing supported configuration. A later save uses the format required by the features in that file.

| File or version | Compatibility |
| --- | --- |
| `Settings.cfg` | AVM 2.2.0 writes format 132. It also reads 117, 121, 122, 123, 124, 128, 129, 130 and 131. Missing options use defaults. Existing theme, keys and panel size are retained. |
| WDP 151 | Required when a group includes shape key members. Restore older presets if you downgrade to 2.0.2. |
| WDP 149 | Custom rules, the custom category and advanced transformation IDs require at least this format. AVM 1.4.8 and earlier cannot read it. Simpler setups can keep older formats. |
| AVM 1.4.8 and the first 1.4.9 release | Both wrote the startup tip setting as off. If AVM cannot distinguish the old placeholder from an explicit choice, standalone mode enables the tip. You can turn it off again. Reading the file leaves it unchanged. |
| AVM 1.4.5 and 1.4.6 | 1.4.5 introduced preset previews during automatic conditions and shared Other weapons bindings. 1.4.6 fixed detection getting stuck after mixed outfit updates. Existing settings, presets and templates carry over. |
| AVM 1.2.2 | This release introduced preset shortcuts and wrote format 122 for settings, WDP and internal armor documents. It could read settings 117 and 121, WDP 117 and previously supported formats. |

AVM can still import legacy WDP formats 104, 107, 108, 109, 110, 115 and 117.

### From WorldDiff115.cfg or earlier

On first launch, AVM archives the old settings and preset directory. It writes a separate numbered WDP for each configured armor set and copies unnumbered WDP files to `Templates`. Only after every armor file succeeds does it commit `Settings.cfg`. It then archives the verified old configuration, unnumbered presets and historical configuration backups.

Migration preserves groups, presets, defaults, conditions, ordering and notes. AVM stops on corruption or a write failure so the original data remains recoverable. If the model has changed or the old data lacks enough information for verification, use **Rematch file**.

[Back to the README](../README.en.md) · [Report an issue](https://github.com/moon135246/ArmorVariantManager-World/issues)
