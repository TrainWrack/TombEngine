# Moveable slot abstraction: behaviour first, properties second

**Phase 1 implementation handoff.** This supersedes the reverted Behaviour-as-property prototype. No prototype code, generated data layout or previous conversation is required. The document describes proposed changes, not completed features.

**Working copies:** engine `C:/Users/barry/source/repos/TombEngine-TrainWreck`; editor, TombLib, level compiler and WadTool `D:/Source/Tomb-Editor`. Both were on `slotAbstraction` at review. Check the current branch, local changes and each repository's AGENTS.md before editing. Use the tracked engine under [TombEngine](TombEngine/) and the source catalogues under `TombLib/TombLib/Catalogs/TEN Property Catalogs/`, not generated Build copies or installed binaries. Consult [PropertySystem.md](TombEngine/Scripting/Internal/TEN/Properties/PropertySystem.md) and the catalogue README. See section 7 for the dependency inventory and exclusions; the three examples in section 4 are not the whole job.

**Decision:** give each WAD moveable a dedicated Behaviour field and each placed moveable an optional override. The resolved behaviour selects both the engine routines and the property catalogue. Keep Hit Effect, Damage Type and references to other objects in the property grid. Do not add a Behaviour property or an extra text label to that grid.

## 1. What a level builder does

1. In WadTool, select ANIMATING1 and open **Assign Behaviour...**. Choose DOG. The WAD list shows **ANIMATING1 (DOG)** and the existing properties window now shows Dog properties, including Hit Points (catalogue default 18). Set Hit Points to 40.
2. Place two copies in Tomb Editor. Both inherit DOG and 40 HP. Give the second a local override of 55 HP. Now change its behaviour to DRAGON_FRONT. The change clears the 55 HP override. The grid shows Dragon properties, including Hit Points (catalogue default 300), Back Segment, Front Bones and Back Bones. Neither Dog value carries over.
3. Assign Back Segment to ANIMATING2, containing a compatible back model. The editor does not require the original DRAGON_BACK asset. The engine spawns ANIMATING2 in the dragon-back role, not another front.
4. The Item Browser still says **ANIMATING1 (DOG)**. The viewport tag for the second placement says **ANIMATING1 (DRAGON_FRONT) [boss_1]**. Change it back to **Inherit from WAD**. The placement now inherits 40 HP from the WAD, not its former 55 HP. Selecting DRAGON_FRONT again uses the native back segment, not the previous ANIMATING2 override.

This example illustrates editing and inheritance, not model conversion. A single model may not have both animation sets. Report missing requirements separately from selection.

## 2. Three IDs with different jobs

| Identity | Example | Controls |
| --- | --- | --- |
| Physical slot | ANIMATING1 | Model, bones, animations, skin, WAD lookup, script identity and slot searches. Never rewrite it to borrow behaviour. |
| Effective behaviour | DRAGON_FRONT | Native routines and gameplay defaults, property definitions, required resources and behaviour-specific checks. |
| Referenced slot | ANIMATING2 | Physical resource for a named role such as Back Segment. A slot ID is not a placed item index. |

Resolve once in this order: **physical WAD and placement -> effective behaviour -> property definitions and values -> referenced assets or items -> initialization**. The editor, compiler and engine must agree on the result. A mapped behaviour is intrinsic: if DOG itself has been assigned another behaviour, choosing DOG still means Dog. Never follow a chain of WAD assignments.

### Dedicated field and shared dialog

| Authoring scope | Selection | Persisted meaning |
| --- | --- | --- |
| WadTool | Default / specific behaviour | Signed `BehaviourID` on `WadMoveable`; -1 means use this physical slot, otherwise store a catalogue ID. |
| Tomb Editor | Inherit from WAD | No instance override. A later WAD change propagates. |
| Tomb Editor | Default (original slot) | Explicit -1 on `MoveableInstance`. Bypass the WAD assignment. |
| Tomb Editor | Specific behaviour | Explicit ID, even if it currently equals the WAD choice. It stays pinned. |

- Add optional versioned WAD2 and PRJ2 chunks for the Behaviour field. Reuse the existing property container at each layer. Missing fields retain native behaviour in old projects. Do not turn an existing user property called `Behaviour` into this field. Preserve the distinction between missing, -1 and 0 on save, clone, copy/paste, WAD transfer and undo.
- Build one TEN-only **Assign Behaviour** dialog in `TombLib/TombLib.Forms/Forms/`, with a shared resolver in TombLib. Open it from WadTool's destination moveable actions and the selected moveable's edit/context menu in Tomb Editor. Make it available even when the current slot has no catalogue entries. Show the slot and inherited choice inside the dialog, not in a new property-grid header.
- Use a searchable list with no greyed-out rows. Show any compatibility diagnostics after selection, not as hardcoded picker rules. OK applies one undoable change, refreshes dependent views and marks the correct document dirty. Cancel changes nothing. Preserve TRX and other engine targets.
- Keep display formatting separate from canonical names. Show `SLOT (BEHAVIOUR)` only when the resolved IDs differ. WadTool's tree and object list and Tomb Editor's Item Browser use the WAD choice. **The viewport uses the selected instance**, including an explicit return to the native slot. At `TombEditor/Controls/Panel3D/Panel3DDraw.cs:1632`, replace only the physical short name in the first line. Keep the script suffix, coordinates, sector, rotation, OCB and trigger lines intact. Resolve from the original placement, not a substituted rendering skin. Refresh after undo/redo and WAD reload.

## 3. Properties follow the behaviour

**Definitions come from the behaviour. Values belong to the asset being edited and its placement.** Borrowing DOG does not require a DOG asset, copy another WAD object's custom HP, or change every Dog in the level.

- Today `WadTool/Forms/FormLuaProperties.cs`, `TombEditor/ToolWindows/ItemProperties.cs` and `LevelCompilerTombEngine.cs` look up definitions by physical slot. Replace all three paths with the same resolved view. Load the effective behaviour's catalogue, including its categories, enum entries, constraints and OCB warnings. Do not merge two full slot catalogues or copy definitions to every ANIMATING slot.
- Resolve each key in order: **placement override > physical WAD override only if its effective behaviour matches the placement > effective behaviour catalogue default > native fallback**. Use the first matching WAD asset, as in `LevelSettings.WadTryGetMoveable`. Merge per key, not by choosing an entire nonempty container.
- Keep **one current set of overrides per WAD moveable and per placement**. Do not create a collection per behaviour or serialize inactive configurations. Deep-copy the current values on duplication. Do not materialize inherited defaults as local overrides.

### Reset on behaviour change

Compare the old and new **effective behaviour IDs** on commit. If they differ, clear all local behaviour properties at the edited layer, including Hit Points, Hit Effect, Damage Type and ObjectID references. Even identical key names do not carry over. Then rebuild the grid using the new definitions and inheritance rules. Changing back is a fresh assignment, not a restore.

- **WadTool:** reset only this WAD moveable's overrides. Changing DOG -> DRAGON_FRONT -> DOG here returns to the DOG catalogue default (18 HP), not a previously configured 40 HP. Do not edit level files from WadTool.
- **Tomb Editor:** reset only the affected placement. Do not modify the WAD or sibling instances. Switching between inherited and pinned choices with the same effective ID preserves local values. Changing a single dependency or editing a WAD property without changing behaviour does not reset other properties.
- **WAD reload or project reopen:** tag nonempty placement overrides with the effective ID they were authored against, not an additional property collection. If an inherited behaviour changed externally, discard mismatched overrides before displaying or compiling them. Mark the project changed and report affected placements on load. The compiler must ignore stale overrides even before the project is resaved. Treat untagged legacy overrides as native. Do not discard anything while a WAD is missing or unresolved. Pinned placements keep their overrides if their effective ID is unchanged.
- **Undo and cancellation:** show a brief inline notice in Assign Behaviour when committing would reset overrides. Commit the field and reset together as one undoable edit. Undo restores the old selection and values; redo reapplies the reset. Cancel and preview do not mutate data. Keep unrelated custom Lua data, OCB, triggers, transform and script identity intact.
- **Default versus Reset:** the two enum definitions are shared, not their values. Default selects the final native setting of the effective behaviour. Reset removes a single local override and resumes inheritance. Changing Damage Type alone does not recompute Hit Effect.

### Catalogue and unrestricted ObjectID

| Setting | Editor representation | Default |
| --- | --- | --- |
| `HitEffect` | Enum: Default, None, Blood, Smoke, Ricochet, NonExplosive, Special | 0 = native. Map remaining indices explicitly, including native `HitEffect::Richochet`. |
| `DamageType` | Enum: Default, None, Any, Explosion | 0 = native. Map remaining indices to `DamageMode`. |
| A dependency such as `MeshSwapSlot` | Generic `ObjectID`: Default, then all catalogued TEN moveables | -1 = the native slot for that role. A concrete ID selects that physical slot, not its behaviour. |

`ObjectID` is a simple reusable value selector. Populate from `TrCatalog.GetAllMoveables(TombEngine)`, including hidden support slots, mesh swaps and slots not loaded in the current WAD. **No allowlist, disabled entries, loaded-only filter or behaviour checks in this control.** Bind signed numeric IDs, not display names or row positions. Preserve unknown saved IDs for repair. The consumer validates what it needs. A mesh asset need not have any controller. Ordinary ObjectID properties must work outside this feature too.

Retain **one mixed-ID moveable entry** for the two common enums in `Catalogs/TEN Property Catalogs/Global/`. The previously reviewed 633-ID selector below scopes these common properties only. It is neither a behaviour list nor an ObjectID filter. Keep dependency properties on their owning behaviour, grouping behaviours when the same role is shared. Split ranges at the existing parser limit of 100 ID steps.

```text
51,53,55,57,59,61,63,65,67,BIGGUN,90-91,100-140,150-197,219-223,GIANT_MUTANT,227-271,274-308,320-419,420-480,800-833,850-906,963,970,973,976,1020-1022,1024-1026,1031-1036,1038-1039,1049-1073,1075-1089,ANIMATING1-ANIMATING100,ANIMATING101-ANIMATING128,1328-1329,BRIDGE_FLAT-BRIDGE_CUSTOM
```

Use the source catalogue in `D:/Source/Tomb-Editor/TombLib/TombLib/` and include it in deployment. Verify installed IDs against the source before testing. The desktop catalogue previously lacked 478-480 and 905-906. Use numeric IDs across the compiler boundary; spelling differs between some editor names and [engine IDs](TombEngine/Objects/game_object_ids.h).

## 4. Replace hardcoded dependencies by role

Audit setup, initialization, control, collision, hit and death routines, animation helpers, save restoration and shared helpers. For each external moveable dependency record its owning behaviour, property key, native default, required/optional status, time of use and validation. Use the same resolved value at every use site. A behaviour-specific reference must appear in both applications whenever that behaviour is active, even on a different physical slot. Keep that role's native default in one engine definition; do not repeat magic slot numbers in XML and callbacks.

| Behaviour / role | Proposed ObjectID property and native fallback | What must change |
| --- | --- | --- |
| BADDY2 and other mesh-swap users | `MeshSwapSlot` -> MESHSWAP_BADDY2 for BADDY2 | Resolve per owner before initialization. [SetMeshSwapFlags](TombEngine/Game/items.cpp#L309) must use that source, validate requested indices and restore the physical base mesh when cleared. [Baddy logic](TombEngine/Objects/TR4/Entity/tr4_baddy.cpp#L219) must use the effective variant, not which Baddy asset is loaded. Audit every swap, including direct mesh copies. |
| DRAGON_FRONT | `BackSegmentSlot` -> DRAGON_BACK; `FrontBonesSlot` -> DRAGON_BONE_FRONT; `BackBonesSlot` -> DRAGON_BONE_BACK | Replace the [setup checks](TombEngine/Objects/TR2/tr2_objects.cpp#L438) and [spawn sites](TombEngine/Objects/TR2/Entity/Dragon.cpp#L118). Back spawns during initialization; bones spawn on death. Bind the back collision role before initialization, validate animation/frame and joint compatibility, and keep the spawned item index for synchronization. Revive from the owner's resolved starting HP, not the global front slot. |
| LASERHEAD | `BaseSlot` -> LASERHEAD_BASE; `TentacleSlot` -> LASERHEAD_TENTACLE | [Guardian setup](TombEngine/Objects/TR5/Entity/tr5_laser_head.cpp#L56) finds **placed** items. Resolve one base and eight tentacles, one per 45-degree yaw, before use. Cache item indices, not slot IDs. Use the same links through destruction. |
| Other linked objects | One ObjectID property per configurable role | See section 7. Include structural companions and all mesh-swap paths. Leave minor enemy spawns, such as harpoons and grenades, unchanged. |

**Do not replace every ID literal with a property.** A check for "am I BADDY2?" uses the effective behaviour. A reference to the owner's own mesh uses the physical slot. A reference to another configurable moveable uses ObjectID. Fixed game rules and unrelated Lara/inventory identity checks remain explicit.

For spawned parts, the owner supplies the required role and the selected slot supplies the model. This applies only to that spawn; never rewrite the referenced slot globally. Reject recursive spawns and guard failed allocation before indexing. For placed parts, the selected slot can match multiple instances. Preserve native matching for unchanged levels; for ambiguous remaps report the conflicting members rather than silently sharing the first match. Distinct companion slots can separate groups. If builders need several groups sharing the same slots and orientations, an explicit group or instance reference is needed; ObjectID alone cannot express that link.

## 5. Compiler and engine contract

The dedicated field solves **which definitions to use**, not **when their values are available**. [LoadItems](TombEngine/Specific/level.cpp#L223) initializes items before the normal Lua property blob is read and [executed](TombEngine/Game/control/control.cpp#L594). Baddy swaps meshes and Dragon spawns its back inside initialization. An override arriving after that is already too late.

1. **Compile from the same view as the grid.** In `TombLib/TombLib/LevelData/Compilers/TombEngine/`, export the physical slot unchanged. Store WAD-level behaviour defaults for dynamic spawns and placement overrides by final exported item index after `PrepareItems` filters and separates AI markers. Do not depend on a Lua name. Do not serialize Behaviour as a property or as a generated Lua assignment.
2. **Make setup data available early.** Write a versioned, bounded data section for the dedicated behaviour mapping and the active configuration needed before initialization. Include setup-time ObjectID roles and any values consumed by initializers, not just a fixed list of three keys. For remapped items, include the active catalogue defaults even when the donor is absent. Ordinary late properties retain their existing Lua workflow. Emit each value once. Do not execute scripts early or rerun initializers.
3. **Keep property lookup isolated.** [PropertyHandler](TombEngine/Scripting/Internal/TEN/Properties/PropertyHandler.cpp) currently falls back to the physical type. Preserve public physical slot identity, but ensure a placement using a different behaviour cannot fall through to that slot's unrelated gameplay defaults. Use a per-physical-slot default profile plus a separate active profile for a different behaviour, shared by matching placements. Resolve local values first. A native DOG's WAD values must not leak into ANIMATING1 (DOG). Update [hit-point initialization](TombEngine/Scripting/Internal/TEN/Properties/PropertyUtils.cpp) accordingly. Verify C++ and Lua reads agree.
4. **Read before dispatch.** Keep the proposed optional section after the dynamic Lua string, separate item reading from initialization and validate lengths, record counts, signed IDs and item indices. Handle legacy empty strings and absent sections. Resolve all behaviours and references before the bridge-first pass, then initialize other items once. Never change the order of user scripts. Report an incompatible target engine before play rather than silently losing the mapping.
5. **Register behaviour independently of assets.** [Setup](TombEngine/Game/Setup.cpp) and family setup routines currently gate many callbacks and companion checks on native assets being loaded. Register intrinsic routines and defaults independently; run resource checks against the actual owner and selected dependencies. Never fake a loaded slot or copy whole [ObjectInfo](TombEngine/Game/Setup.h) records per item. Cache the resolved ID on [ItemInfo](TombEngine/Game/items.h) and the role values needed by that behaviour. No per-frame catalogue or property-name lookups.
6. **Use the effective definition consistently.** Cover [activation and control](TombEngine/Game/items.cpp), [collision](TombEngine/Game/collision/collide_item.cpp), bridge classification, triggers, AI, LOT, hit routines and gameplay metadata. Keep model and animation indexing physical. Validate required meshes, joint flags and animations before foreign initialization. Avoid changing shared model data for sibling instances.
7. **Handle errors at the point of use.** WadTool can reference assets provided by another WAD. Check the complete level at compile time and recheck in the engine. Diagnose the owner, behaviour, role and requested slot. For a missing optional resource skip that feature with a warning. For an unsafe required dependency reject the configuration before initialization; never index an invalid item, run half an initializer or let [ObjectHandler](TombEngine/Game/Setup.cpp) substitute an arbitrary loaded asset.
8. **Preserve lifecycle.** Reset cached state on slot reuse and unload. Recompute on fast reload, including when only dynamic data changed. Restore type maps before dependent item data in [savegame.cpp](TombEngine/Game/savegame.cpp); validate behaviour and companion identity before restoring typed state. Restore spawned links without duplication, rebuild placed links safely and preserve current health and missing meshes. Cover hub transfers. Assignment is an authoring operation, not a live Lua behaviour switch.

**Explodable meshes remain inherited.** ANIMATING1 (SKELETON) uses the [Skeleton default](TombEngine/Objects/TR4/tr4_objects.cpp#L280) of `0xA00` (indices 9 and 11) in [laser-sight](TombEngine/Game/control/los.cpp) and [projectile](TombEngine/Game/Lara/lara_one_gun.cpp) checks. The physical model must have compatible parts. Do not confuse the mask with the item's current visible meshes. An editable BitMask control is deferred to Phase 2.

## 6. Delivery and acceptance

| Step | Acceptance test |
| --- | --- |
| 1. Shared assignment and display | Round-trip a WAD choice, inherited placement, explicit native placement and pinned placement. Check the WAD list, Item Browser and selected 3D tag separately. No extra label or Behaviour row in the property window. Check cancel, undo, duplication and WAD reload. |
| 2. Behaviour-driven properties | Test DOG -> DRAGON_FRONT -> DOG at both layers. Expect 18 HP after a WAD reset, or inherited 40 HP after an instance reset, never the discarded 55 HP. Verify no stale enum or companion values after saving, reopening, compiling or externally changing the WAD. Test same-ID pinning, undo/redo, missing WAD recovery, duplicate WAD order, unnamed items and no donor asset. |
| 3. Native dispatch | ANIMATING1 (DOOR_TYPE1) uses closed/open states, sector blocking, flips, pathfinding and collision like a native door with no donor loaded. A second native placement stays unchanged. Test enum defaults/overrides and Skeleton head shattering. |
| 4. Dependency examples | Use two BADDY2 instances with different swap assets. Spawn a dragon back and both bone models from custom slots. Use custom placed Guardian slots. Check missing, incompatible, duplicate and recursive references, failed spawns, save/load and hub return. |
| 5. Complete dependency audit | Track each family and every configurable external slot through setup and callbacks. Test native defaults and substituted slots. Record required assets and unsupported cases. A door demo alone is not evidence of universal support. |
| 6. Regression and release | Old projects, levels and saves retain native mappings. Test malformed data, fast reload, recycled items, original Lua names, script ordering and frame cost. Ship compatible editor, engine and catalogues together. |

**Completion criteria:** start with the editor and Dog switch test, then carry the change through both repositories. Build the engine (Debug x64, [TombEngine.sln](TombEngine.sln)), Tomb Editor and WadTool. Run relevant TombLib and editor tests. Add matching writer/reader fixtures for native, WAD, instance, unnamed and malformed cases. For each structural role test Default, a replacement without the native asset, and a missing/incompatible selection. Test two instances with different settings and a save/load cycle. Report which builds, automated tests and in-game checks actually ran and what remains unverified. Do not claim that a successful build verifies in-game behaviour.

**Out of scope:** bit-field UI (Phase 2), automatic model conversion, live behaviour switching, extra property-window headers and minor spawned items. Do not reintroduce Behaviour as a Lua property.

## 7. Dependency inventory for implementation

**Audit baseline:** engine `c0d45b443`, editor `32f6f9b2d`. The source pass covered the 485 tracked C++ translation units and 651 headers under [TombEngine](TombEngine/). It screened ID constants, direct object lookups, swap and animation helpers, registration guards and linked-item operations. This is a static inventory, not proof of runtime coverage. Repeat the pass on the implementation checkout. Do not search the duplicate source under Build or assume the examples in section 4 are exhaustive.

**Selection rule:** expose a reference when a level builder needs to substitute an asset, companion or placed object that the behaviour depends on. Keep projectiles, ammunition, minor enemy spawns, debris and transient effects native. This includes harpoons, grenades, rockets, darts, knives, disks, rocks, fireballs and Bartoli's timed transformation effects. Do not add properties merely because a routine calls `SpawnItem`. Conversely, a dragon's back, skateboard or hammer head is a structural part even when created at runtime. Death bones remain configurable as part of the Dragon assembly.

The keys below are proposed, not existing XML. Use the same key for the same role across behaviours. Default preserves native selection logic, including fallback order, ranges, no asset and optional parts. Never turn a missing optional asset into a new mandatory level requirement.

### A. Mesh and animation sources

| Owner(s) | Expose | Native behaviour and verification |
| --- | --- | --- |
| BADDY1, BADDY2, GUIDE | `MeshSwapSlot` | [TR4 setup](TombEngine/Objects/TR4/tr4_objects.cpp): MESHSWAP_BADDY1, MESHSWAP_BADDY2 and MESHSWAP2 respectively. Cover initial equipment and later weapon, hand, finger and head changes. |
| MAFIA2, CYBORG, IMP, ROMAN_GOD1/2 | `MeshSwapSlot` | [TR5 setup](TombEngine/Objects/TR5/tr5_objects.cpp): corresponding MESHSWAP_* asset, including the computed Roman variant. Verify actual uses, not just assignment. |
| VON_CROY, GLADIATOR and variants using Guard's swap calls | `MeshSwapSlot` | [Von Croy](TombEngine/Objects/TR4/Entity/tr4_von_croy.cpp), [Gladiator](TombEngine/Objects/TR5/Entity/tr5_gladiator.cpp) and [Guard](TombEngine/Objects/TR5/Entity/tr5_guard.cpp) call the helper even when no source is assigned. Preserve no-swap on Default where applicable. Audit ELECTRICAL_LIGHT's self assignment separately: a self-reference uses the physical model, not a mandatory donor. |
| MONKEY | `KeyMeshSwapSlot`, `MedipackMeshSwapSlot` | [Direct mesh selection](TombEngine/Objects/TR3/Entity/tr3_monkey.cpp#L138) uses MESHSWAP_MONKEY_KEY or MESHSWAP_MONKEY_MEDIPACK. Preserve the AI condition and mask semantics. Do not remap inventory IDs. |
| SWORD_GUARDIAN, SPEAR_GUARDIAN, SHIVA | `StatueSlot` | [Sword](TombEngine/Objects/TR2/Entity/tr2_sword_guardian.cpp), [spear](TombEngine/Objects/TR2/Entity/tr2_spear_guardian.cpp) and [Shiva](TombEngine/Objects/TR3/Entity/Shiva.cpp) use corresponding *_STATUE assets. Replace setup checks and direct mesh indexing. Restore the owner's actual meshes, not the named native enemy. |
| GOON_SILENCER2/3, MERCENARY_AUTOPISTOLS2, BABOON_INV/SILENT | `AnimationSourceSlot` | Native fallbacks are GOON_SILENCER1, MERCENARY_AUTOPISTOLS1 and BABOON_NORMAL respectively. Verify [TR2](TombEngine/Objects/TR2/tr2_objects.cpp) and [TR4](TombEngine/Objects/TR4/tr4_objects.cpp) setup plus subsequent animation reads. |
| GUARD1; SWAT_PLUS, MAFIA, SCIENTIST, GUARD2/3 | `AnimationSourceSlot` | [TR5 setup](TombEngine/Objects/TR5/tr5_objects.cpp#L131): GUARD1 falls back to SWAT; the other five try SWAT, then GUARD1. Default retains usable local animations first. An explicit selection chooses that source. Resolve per item; [AssignObjectAnimations](TombEngine/Objects/Utils/object_helper.cpp) currently copies into shared slot storage. Test two instances sharing one model with different sources. |
| SNOWMOBILE and other vehicles | `TrackMeshSlot` for SNOWMOBILE; `RiderAnimationSlot` where used | [Skidoo](TombEngine/Objects/TR2/Vehicles/skidoo.cpp) uses SNOWMOBILE_TRACKS. Audit rider animation sources for snowmobile, speedboat, quad, kayak, UPV, minecart, rubber boat, jeep, motorbike and BIGGUN (LARA_BIGGUN_ANIM). Include kayak and minecart hand meshes. These are vehicle-owned asset references, not a change to Lara's behaviour. |

### B. Structural parts and placed links

Include DRAGON_FRONT and LASERHEAD from section 4. For placed references, an ObjectID narrows the candidate set; it does not replace the original matching rule. For spawned references, check allocation, lifetime, teardown and save restoration as well as initial creation.

| Owner | Expose and native target | Preserve |
| --- | --- | --- |
| SKATEBOARD_KID | `SkateboardSlot` -> SKATEBOARD | [Manual creation](TombEngine/Objects/TR1/Entity/SkateboardKid.cpp#L65) uses CreateItem rather than SpawnItem. Keep the owned index, pose, animation and room synchronized. |
| THOR_HAMMER_HANDLE | `HeadSlot` -> THOR_HAMMER_HEAD | Trust [registration](TombEngine/Objects/TR1/tr1_objects.cpp#L252), not the inverted local names in [ThorHammer](TombEngine/Objects/TR1/Trap/ThorHammer.cpp#L47). Preserve the head's separate collision and synchronization. |
| SNOWMOBILE_DRIVER | `ArmedVehicleSlot` -> SNOWMOBILE_GUN; `RideableVehicleSlot` -> SNOWMOBILE | [Driver](TombEngine/Objects/TR2/Entity/tr2_skidman.cpp) creates a vehicle and converts it on death. Preserve this deliberate transition and rebuild its role, not just its model. |
| WRECKING_BALL | `AnchorSlot` -> WRECKING_BALL_ANCHOR; `ChainSlot` -> WRECKING_BALL_CHAIN | [Wrecking ball](TombEngine/Objects/TR5/Trap/tr5_wreckingball.cpp#L164) reclaims owned links, searches nearest unclaimed placements and creates parts. Update ownership markers, link order, bounding boxes and restoration. |
| DOPPELGANGER, ELECTRIC_BALL | `OriginSlot` -> DOPPELGANGER_ORIGIN (1085); `ImpactPointSlot` -> ELECTRIC_BALL_IMPACT_POINT | [Origin](TombEngine/Objects/TR1/Entity/tr1_doppelganger.cpp) matches OCB. [Impact points](TombEngine/Objects/TR1/Trap/ElectricBall.cpp) use room, OCB and random choice. Preserve optionality and update loaded checks. |
| HORSEMAN, PUNA_BOSS | `HorseSlot` -> HORSE; `LizardSlot` -> LIZARD | [Horseman](TombEngine/Objects/TR4/Entity/tr4_horseman.cpp#L236) matches OCB and can be unmounted. Keep radius changes local. [Puna](TombEngine/Objects/TR3/Entity/PunaBoss.cpp#L77) activates preplaced living hidden lizards in the same room. Also update [boss setup](TombEngine/Objects/Effects/Boss.cpp#L287). |
| FLAME_EMITTER3 | `ArcTargetSlot` -> ANIMATING3 | [Electrical arcs](TombEngine/Objects/Effects/flame_emitters.cpp#L434) with OCB >= 3 use two targets: matching OCB and zero OCB. Validate both and joint 0. |
| GUIDE and Guard family | `TorchPropSlot`; `RopePropSlot`, `SeatPropSlot`, `KeypadSlot` | [Guide](TombEngine/Objects/TR4/Entity/tr4_guide.cpp#L669) matches position. [Guard](TombEngine/Objects/TR5/Entity/tr5_guard.cpp) matches room and OCB during initialization and control. Preserve ANIMATING1-15 as the default search range for props, PUZZLE_HOLE8 for the keypad. The keypad is a placed prop, not a remapped inventory system. |
| OBELISK, hammer puzzle, RAISING_COG and HIGH_OBJECT1 | `CageSlot`, `PulleySlot`, `ObeliskSlot`, `TriggererSlot` where consumed | Check [obelisk](TombEngine/Objects/TR4/Object/tr4_obelisk.cpp), [hammer](TombEngine/Objects/TR4/Trap/tr4_hammer.cpp), [cog](TombEngine/Objects/TR5/Switch/tr5_raisingcog.cpp) and [high object](TombEngine/Objects/TR5/Object/tr5_highobject.cpp). Defaults OBELISK_CAGE, PULLEY, OBELISK, TRIGGER_TRIGGERER. Keep trigger lists, OCBs, alignment, position and reverse cleanup. |
| WRAITH3/4, COMPSOGNATHUS, FISH_EMITTER | `TrapSlot` -> WRAITH_TRAP; `CorpseSlot` -> CORPSE | Keep [trap eligibility](TombEngine/Objects/TR4/Entity/Wraith.cpp#L385), including Wraith 4's option. Preserve active, grounded, same-zone and water checks in [Compsognathus](TombEngine/Objects/TR3/Entity/Compsognathus.cpp) and [FishSwarm](TombEngine/Objects/TR3/Entity/FishSwarm.cpp). |
| MINE and SENTRY_GUN | `SentrySlot` -> SENTRY_GUN; `SmokeEmitterSlot` -> SMOKE_EMITTER_BLACK | [Mine](TombEngine/Objects/TR4/Trap/tr4_mine.cpp) modifies a placed target; [sentry](TombEngine/Objects/TR4/Entity/tr4_sentry_gun.cpp) removes placed room emitters. Preserve room scope, not a global deletion. |

### C. Checks that must not become arbitrary slot selectors

- Keep faction tests, self/variant checks, classifications of objects hit by weapons or vehicles, and Lara/inventory rules separate from configurable object links. Check [Senet](TombEngine/Objects/TR4/Object/tr4_senet.cpp) piece groups and room targets, scales/Ahmet, minecart switches, opposing wraiths and pushable ranges. Use behaviour for class tests; if a routine actually selects a configurable external resource, record and expose that role instead. Do not convert room numbers, trigger links or AI markers into ObjectID properties.
- Check [RendererDraw](TombEngine/Renderer/RendererDraw.cpp) and related emitter routines for native-slot gates on bats, rats, fish, beetles, locusts and waterfalls. A remapped emitter must use its actual rendering source, not require its original slot just to pass a loaded check. Check HUD, collision, trigger, AI, bridge, save and script paths outside the object folder. Preserve physical public slot searches.
- Re-run the inventory during implementation across **all tracked engine sources**, including indirect helpers, computed IDs, comparisons, shared data writes and nonstandard creation paths. For each new candidate record owner, role, default, usage sites, handling of absent assets and test or reason for exclusion. Check both directions of each link. Do not assume the static scan proves absence of further dependencies.
