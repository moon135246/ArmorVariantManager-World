# Custom conditions and transformations · World 1.4.9 and later

[简体中文](自定义变身.md) · **English** · [Shape key integration](ShapeKeys.en.md)

Use a condition to switch presets when the hunter's health, weapon or action changes. You can create your own rules for an ordinary outfit without a transformation plugin, special mesh IDs or an INI file. If an outfit already has transformation rules, you can [import them by ID](#import-advanced-transformation-rules).

## Try a rule at half health

1. In one group, save two presets, such as *Normal* and *Damaged*. Make *Normal* the default.
2. Turn off **Enable preset shortcuts** if it is on. Open **Conditions** and check **Enable conditions** and **Use for this armor**. In **Single** mode, select **Custom rules**. To run custom rules alongside other types, select **Parallel** and check the types you want.
3. Click **New rule**. Under **Examples…**, choose **Draw at half HP**. Under **Switch preset**, pick the group and *Damaged*. Use **Add group** to change several parts together.
4. Click **Save rule**. With a weapon drawn at 50% health or less, *Damaged* takes effect. Sheathing your weapon or healing above 50% restores *Normal*. Check **Latch** if you want to keep the triggered look until reset.

You can try an expression before assigning it a preset. In a small window, click **Manage** to view, edit or copy rules in a separate view.

## Write a condition

In **Build condition**, choose a field, comparison and value. Click **Insert**, then **AND** or **OR** to join another test. When live data is available, **Use current** captures a value such as the current action ID for insertion. **Replace** overwrites the entire expression in the draft. **Cancel** leaves the saved rule unchanged.

You can also type directly into the expression box. AVM accepts Chinese or English field names. English field names are case-insensitive. For a weapon value, use its [numeric ID](#weapon-ids) or Chinese name. For example, Long Sword is `weapon == 3`.

- Comparisons use `==`, `!=`, `<`, `<=`, `>` and `>=`.
- Use ASCII operators. AVM evaluates `!` (NOT) first, then `&&` (AND), then `||` (OR). Parentheses change the order.
- Each expression can contain up to 512 UTF-8 bytes, 96 tests and logical operations in total, and 16 nested levels of parentheses or negation. The editor evaluates only the supported fields and operators. It cannot run scripts or read arbitrary addresses.

### Examples

| When to switch | Expression |
| --- | --- |
| Weapon drawn at half health or below | `drawn && hp <= 50` |
| Alive with less than a quarter of full health | `hp > 0 && hp < 25` |
| Long Sword with red aura or Dual Blades in Archdemon Mode | `(weapon == 3 && spirit == 3) \|\| (weapon == 2 && archdemon)` |
| Dual Blades in Archdemon Mode with Demon Mode off | `weapon == 2 && archdemon && !demon` |
| Action IDs 49265 through 49270, inclusive | `lmt >= 49265 && lmt <= 49270` |
| Bow at charge level 3 or Insect Glaive with all three extracts | `(weapon == 11 && bow == 3) \|\| (weapon == 10 && extracts == 3)` |
| Fallback when no higher-priority rule selects this group | `true` with priority 99 |

### Fields

| English field | Chinese field | Accepted values |
| --- | --- | --- |
| `hp` or `HealthPercent` | 血量 | Percentage from 0 to 100. Both `25.5` and `25.5%` work. |
| `health`, `maxhealth` | 生命值、生命上限 | Current and maximum HP in points. |
| `sheathed`, `drawn` | 收刀、拔刀 | Use either on its own. An action ID of 32768 or higher counts as drawn. |
| `lmt` | 动作 | Current action ID, a nonnegative integer. |
| `weapon` or `WeaponType` | 武器 | A weapon ID from 0 to 13 or the Chinese weapon name. |
| `spirit` | 气刃 | Long Sword aura level. 0 none, 1 white, 2 yellow, 3 red. |
| `demon`, `archdemon` | 鬼人化、鬼人强化 | Dual Blades Demon Mode and Archdemon Mode. The two flags can both be true. |
| `extracts`, `mask` | 灯数、灯色 | Insect Glaive extract count (0–3) and color mask. Add 1 for red, 2 for white and 4 for orange. Red and orange together give 5. |
| `bow`, `hammer` | 弓蓄力、锤蓄力 | Charge level. 0 means uncharged and 1–3 are the three charge levels. |
| `chargeblade` | 盾斧 | 0 sword, 1 axe, 2 charged shield, 3 charged sword, 4 charged shield and sword, 5 Savage Axe, 6 all three buffs. |
| `switchaxe` | 斩斧 | 0 axe, 1 sword, 2 Power Axe, 3 amped. |
| `map` | 地图 | Current map ID, 0–65535. |
| `true`, `false` | 始终、从不 | Always true and always false. |

### Weapon IDs

These IDs follow the game's internal order. The English names help you look up the number. Use the ID or the Chinese name in an expression.

| ID | Weapon | Chinese name |
| ---: | --- | --- |
| 0 | Great Sword | 大剑 |
| 1 | Sword & Shield | 片手剑 |
| 2 | Dual Blades | 双刀 |
| 3 | Long Sword | 太刀 |
| 4 | Hammer | 大锤 |
| 5 | Hunting Horn | 狩猎笛 |
| 6 | Lance | 长枪 |
| 7 | Gunlance | 铳枪 |
| 8 | Switch Axe | 斩斧 |
| 9 | Charge Blade | 盾斧 |
| 10 | Insect Glaive | 操虫棍 |
| 11 | Bow | 弓 |
| 12 | Heavy Bowgun | 重弩 |
| 13 | Light Bowgun | 轻弩 |

## Which rule takes effect?

**Matched** in the editor means the expression is true. **Active** in the list means AVM actually selected the rule.

- Rules compete only when they target the same group. Lower numbers take priority. In **Parallel**, AVM compares the condition type's priority first, then the individual rule's priority.
- At equal priority, handwritten rules take precedence over imported ones. Ties within the same kind follow the saved order.
- Unavailable data stays unknown, even under negation. For example, `!demon` will not match while you are using a different weapon. When combining weapon-specific states, include a weapon check in each branch as in the examples above.

### Keep a result with Latch

**Latch** records a match only while HP is above zero. It clears when HP reaches zero, you change map or character, pause conditions, reload, edit a rule or click **Reset latches**. If the condition still matches after reset, it can trigger again. Save selection previews do not keep latched results.

## Import advanced transformation rules

1. Equip the mod and open AVM. Detection covers only equipped appearances with a matching `.mod3` file under `nativePC`. You can also click **Detect rules** or **Regenerate presets**.
2. Check the source, armor part, mesh count and visibility result. Ordinary meshes can share the same IDs. Select only the IDs specified by the mod author. ID 0 starts unchecked. **Skip** remembers the decision for this outfit. You can still run detection manually.
3. Choose an import action from the table below. **Replace & enable rebuilds the entire armor preset file, even when only a few IDs are selected.**
4. Open **Conditions → Custom rules** to inspect the rules by ID. Each ID gets its own show and hide presets. Edit the trigger, select a group preset, pause the rule or copy it to make your own. Several IDs can change together.

| Action | When to use it |
| --- | --- |
| **Create & enable** | Set up an outfit for the first time. |
| **Append & enable** | Add transformation groups to an existing setup while preserving its presets. |
| **Update managed rules** | Refresh selected advanced IDs. AVM backs up the file and replaces only imported rules for those IDs. Your own conditions and presets stay in place. |
| **Replace & enable** | Back up the current file and rebuild all presets for the armor. |

### Rule source and order

AVM reads the `[RuleN]` sections of `nativePC/plugins/MHWI-VisualControllerExtended.ini`. If the file is absent, it offers the 49 rules built into version 1.4.0 of MHWI-VisualControllerExtended. You can import these without installing the advanced plugin DLL. An empty, malformed, unsupported or oversized file produces an explanation. Saved AVM presets continue to work.

By default, IDs 30 and 31 handle sheathing and drawing. IDs 32–35 handle Long Sword aura and Insect Glaive extracts. A custom INI can define other IDs or replace individual defaults. If an existing group already controls a mesh, review the conflict warning before importing it again.

AVM imports rules in ascending numerical order. For each ID, the first matching rule determines visibility. Either a show or a hide result can latch. When nothing matches or required data is unavailable, the mesh keeps its original visibility.

Imported conditions are saved in the armor's WDP. After changing the external INI, update the imported rules manually. AVM only reads the original INI.

### Supported INI settings

Each rule needs `Id` and `Return`. Mesh IDs can be decimal or hexadecimal. Use the default `IdOffset=4`. The file can contain up to 128 rule sections and be up to 1 MiB in size.

| Setting | Meaning |
| --- | --- |
| `Id`, `Return` | Target mesh ID and visibility. Use `Return=1` to show or `Return=0` to hide. |
| `WeaponType` | Weapon ID from the table above. |
| `Spirit`, `SpiritMin`, `SpiritMax` | Long Sword aura level or range. |
| `LmtMin`, `LmtMax` | Action ID range. |
| `Demon`, `DemonMin`, `DemonMax`, `Archdemon` | Dual Blades mode flags. |
| `HealthPercentMin`, `HealthPercentMax`, `HealthPercentAbove` | Percentage thresholds. |
| `LatchUntilReset` | Use 1 to keep the outcome until reset or 0 to evaluate it normally. |

`Min` and `Max` include the boundary. `Above` requires a strictly greater value.

### Use the same INI with the original plugin

Put each section header, such as `[Rule9]`, on a line by itself. Place comments on the line above it. The original 1.4.0 plugin ignores a header with a trailing comment and may assign the fields below it to the preceding section. AVM recognizes the header, so the two plugins could produce different results. Use decimal 0 or 1 for `Return` and `LatchUntilReset`.

Include `WeaponType` for weapon-specific states. For example, use `WeaponType=2` together with `Demon=1` for Dual Blades in Demon Mode. AVM checks the weapon before interpreting values shared by several weapon types.

If the original plugin is installed, keep **Settings → Compatibility → Prioritize AVM over transformation plugins** on to let AVM control matching meshes on your hunter. If you turn it off, the original plugin takes priority on the meshes it actually matches. This override applies to the local hunter.

Conditions and preset shortcuts are mutually exclusive. Turning off shortcuts preserves your saved combinations. Press **Ctrl+F9** to pause AVM control and restore the game's visibility.

### Example INI

This example assumes the outfit uses ID 500. Rule 1 hides those meshes when health drops to 25% or less and keeps them hidden after healing. Rule 2 shows them in other cases. Keep your existing configuration and use this as a reference.

```ini
[Rule1]
Id=500
HealthPercentMax=25
LatchUntilReset=1
Return=0

[Rule2]
Id=500
Return=1
```

## Backups and downgrades

Back up `nativePC/plugins/WorldDiff` before upgrading. Custom conditions, the custom category and advanced transformation groups require at least WDP 149. Share those files with players using AVM 1.4.9 or a later compatible build. Groups with shape key members use WDP 151 and need AVM 2.1.0 or later. See [Shape key integration](ShapeKeys.en.md).

Simpler armor setups can keep earlier file formats. `Settings.cfg` uses format 132. To downgrade, restore the older DLL and the corresponding older armor WDP files together.
