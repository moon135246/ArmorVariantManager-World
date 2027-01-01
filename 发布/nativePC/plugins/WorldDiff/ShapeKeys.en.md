# Shape key integration · World 2.2.2

[简体中文](形态键联动.md) · **English** · [Custom conditions](CustomConditions.en.md)

Armor Variant Manager (AVM) saves groups and presets. [World ShapeKeySystem](https://github.com/moon135246/ShapeKeySystem-World) (SKS) finds the shape keys on the equipped models and applies their weights. You can switch an outfit's meshes and shape keys together with one preset.

Install an SKS build that supports **ABI 1** and equip a mod with shape keys. The original SKS 1.0.3 release lacks this interface. AVM uses the SKS plugin already loaded by the game. If the interface is unavailable, mesh visibility, presets and conditions still work. World Plugin Hub is optional.

## Create a group

1. Open **Parts & materials** and click **New group**. To change an existing group, select it and click **Members**.
2. On the right, check materials under **Visibility**, keys under **Shape keys**, or both. The **Selected** list in the middle keeps your choices when you switch tabs. Checking a box only adds a member to the group. It leaves the current visibility and weights alone.
3. Name the group and click **Confirm**. A materials-only group opens **Visibility**. A group with only shape keys opens **Free adjustment**. In a mixed group you can switch between both views. All members share the same preset list in the middle.

### Save two looks for a jacket

Create a group called *Jacket*. Add the jacket material and the `Corset` key. Set up each row below and click **Save new** after entering the preset name.

| Preset | Jacket material | `Corset` weight |
| --- | --- | --- |
| Fitted | Visible | 0.80 |
| Loose | Hidden | 0.00 |

Select either preset to switch both settings at once. You can also assign the preset to a shortcut or a [custom condition](CustomConditions.en.md).

AVM keeps saved members through outfit changes and while SKS is missing. If a member no longer matches, you can remove it from the middle list under **Members**. **Confirming removal clears that member's adjustments from every preset in this group.** To discard the edit, click **Back**, then **Cancel**.

## Which group controls a key?

| Group | How it works |
| --- | --- |
| **Main** | Controls keys that have no regular group. |
| Regular group | Has exclusive use of its selected keys among regular groups. A key that already belongs to a group shows the group name. |
| **Global group** | Can share keys with any other group. Its weights take priority over regular groups and Main. |

When you move a key from Main to a regular group, the new group's working settings inherit the manual weight and individual mesh overrides. AVM suspends the original entries in Main. Removing the member or deleting the group makes those entries available again.

If several groups set the same key, AVM checks global groups first, then regular groups, then Main. Within each type it works from top to bottom. Releasing a key in a global group brings back the next applicable weight. If no group controls the key, SKS drives it.

### Set a value or release control

**A weight of zero still holds control.** Use **Control** to pin a value, including zero. Use **Release** to let the next group or SKS drive that slider.

Open **More** for these actions.

- **Copy from another preset** copies individual values that match this group's members.
- **Follow all** releases this group's shape settings. Other groups keep theirs.
- **Transitions** offers **Follow dissolve**, **Instant** and **Custom fade**.

Older presets can still apply saved combinations. Individual weights take priority over those bindings. The current **Shape keys** page offers free adjustment only. To remove both legacy bindings and individual adjustments from a preset, back it up, choose **More → Follow all**, then save or overwrite the preset.

## Set negative weights or go above 1

Open **Free adjustment → More → Preferred scale** and select **0 to 1**, **−1 to 2** or **−10 to 10**. Your manual choice is restored at startup. The default is 0 to 1. With extended SKS support, relative keys originally ranging from 0 to 1 accept typed weights such as `-0.5` and `1.5`, up to ±10.

- **Linked controls.** When you see **Preferred scale · Synced with SKS**, choose a range here or in **Expression → Advanced → Range** in SKS. Both panels update together. AVM starts with the SKS preference, which SKS saves in `WorldShapeKeys/ui.ini`. If the panel says **Waiting for SKS**, let SKS finish starting before choosing a scale.
- **Independent controls.** The official SKS 1.2.3 release supports extended weights but lacks the scale interface. AVM and its Hub page then share `WorldDiff/ShapeScale.cfg`. Linking preserves this file so returning to the earlier SKS restores the local AVM preference.
- Initial weights reported by SKS, saved presets and typed weights can temporarily widen individual sliders. With 0 to 1 selected, a weight of 1.75 or −0.75 uses −1 to 2, while −3.25 uses −10 to 10. Other rows and the preference in both panels stay unchanged. A wider preferred scale takes precedence.
- Hover over a slider to see its actual range. The range stays fixed while dragging and updates on release. The shared value and expanded mesh rows adjust independently. Changing scales leaves weights untouched.
- Custom ranges spanning 0 to 1 within −10 to 10 respect the author's limits. For example, a key limited to −5 to 5 stops there even on the widest scale. Other custom ranges, locked keys and absolute time retain their original scales.
- Numbers outside 0 to 1 appear in orange. AVM shows a warning the first time you manually go outside that range each session. Start with small changes and check for clipping or distorted expressions.
- Existing models work without re-exporting. Save the preset to recall these weights through shortcuts and conditions. Older SKS builds apply the original limits while AVM keeps the extended values in your preset.
- If a mesh with the same key name has a custom range extending outside 0 to 1, the shared slider keeps its original write limits. Click **Expand** to adjust eligible meshes individually. Legacy combination strengths retain their original limits.

## Adjust keys that share a name

Suppose three meshes on the same armor set have a key named `Corset`. AVM shows one row for them.

1. Set the shared slider to **0.60**. All three meshes follow it, each within its own weight limits.
2. Expand the row and set one mesh to **0.30**. Change the shared slider to **0.80**. The other two follow the new value while the overridden mesh stays at **0.30**.
3. Click **Follow** on the overridden mesh to use the shared value again. Clicking **Release** on the shared slider releases only the shared weight. Individual overrides stay in place.

Older per-mesh values remain independent. **Mixed** indicates different values. If every mesh has an override, click **Follow** on each row or choose **Unify** and confirm the weight you want to use. AVM keeps bindings it cannot currently match.

AVM compares original key names, including capitalization, and ignores trailing level-of-detail suffixes such as `_LOD0` and `_LOD1`. Two different keys with the same translated label stay separate. Absolute time (`@time`) is always adjusted per mesh.

### Filter the list

Both **Free adjustment** in Main and the group member picker show **Uncategorized** by default. Only **Face** and **Expression** start hidden. Empty categories and the label `不分类` are included in **Uncategorized**.

- Click **Filter** or **Filtered** to open the category list. The menu stays open as you check items. A dash means some categories are selected. Click **All categories** to select all, then again to deselect all.
- **Clear filters** shows every category. **Defaults** hides Face and Expression again. Both clear the search text and other filters while keeping expanded rows open. Switching armor sets restores the default filters.
- A shared row appears when any of its meshes matches your search. **The shared slider still affects every following mesh on that armor set**, including meshes hidden by the filter. Expand the row first to change only one mesh.

## Outfit changes, other hunters and NPCs

AVM sends SKS only the keys you have chosen to control. If you reclaim a key in SKS, click **Reapply** in AVM when you want AVM to control it again. Changing an unrelated piece, such as the waist, leaves reclaimed keys alone.

After an outfit change, AVM matches each key by armor part, model path, mesh signature and original key name. Ambiguous matches stay pending. Valid NPC controls persist through a brief outfit change on your hunter or a change to an NPC piece without shape keys. Replacing a piece that carries keys triggers rematching.

Hunters wearing matching equipment evaluate their own conditions. NPCs registered by World Makeover follow matching base presets. Effects appear only on your screen. Facial expression controls outside AVM's selection keep working.

NPCs missing their original face model can still use independent equipment keys with a compatible SKS build. **SKS 1.0.5 or later** is recommended. Keys that depend on face input wait for the face model to return.

## Share a preset or roll back

With shared groups, the armor's `.wdp` contains both shape weights and visibility settings. Recipients need the matching outfit and an SKS build with ABI 1. Include a companion `.wsk` file only if the preset still references a legacy SKS author preset. AVM leaves personal SKS settings untouched.

**Back up the WorldDiff folder before upgrading.** Presets with shape key members use WDP 151. AVM 2.0.2 and the WDP 150 test build cannot read these files. AVM can load older WDP files and leaves them untouched during installation. If you downgrade, restore the corresponding older presets as well.
