# Data import & first-run setup guide

This is the one-time editor setup needed to turn the C++ scaffold in `Game/Source/` into
something you can press Play on. None of this can be done from text/code - DataTable assets,
GameplayEffect/GameplayAbility Blueprints, Behavior Trees and the level itself are all binary
editor assets. Everything below assumes Unreal Engine 5.8 (set in `ShadowGods.uproject` -
adjust `EngineAssociation` first if you're on a different 5.x and right-click the `.uproject` >
"Switch Unreal Engine version") and Visual Studio 2022 with the "Desktop development with C++"
and "Game development with C++" workloads plus a Windows 11 SDK.

## 1. First compile

1. Right-click `ShadowGods.uproject` > "Generate Visual Studio project files" (Windows) - this
   reads `Source/*.Target.cs` and `Source/*/*.Build.cs` and creates the `.sln`.
2. Open the `.sln`, set the startup project's config to `Development Editor`, build.
3. The C++ has been reviewed against the UE 5.8.2 engine headers (5.8 removed
   `Add/RemoveReplicatedLooseGameplayTag`, for example), but if a build still fails, send the
   compiler output back for a fix-up pass rather than hand-patching blindly, since several files
   share small helper patterns (e.g. every `UGA_*` ability follows the same `CommitAbility` →
   `K2_EndAbility` shape).
   - Only the `Development Editor` (`ShadowGodsEditor`) and `ShadowGods` (Game) targets build
     with a launcher-installed engine. `ShadowGodsServer` needs a source-built engine; until then,
     run a dedicated server from the editor binary - see `control-plane-integration.md`.
4. Once it compiles, open the project in-editor. `GameplayAbilities` should already show as
   enabled under Edit > Plugins (it's listed in `ShadowGods.uproject`).

## 2. Import the DataTable CSVs

All 7 CSVs live in `Game/Content/Data/*.csv`. For each one:

1. In the Content Browser, navigate to `Content/Data/`.
2. Right-click > Miscellaneous > Data Table (or use "Import" and pick the CSV directly).
3. When prompted for a row structure, pick the matching struct - **the asset name must exactly
   match** what the C++ loads via `LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/<Name>.<Name>"))`:

   | CSV | DataTable asset name | Row struct |
   |---|---|---|
   | `DT_Races.csv` | `DT_Races` | `FST_RaceDefinition` |
   | `DT_Classes.csv` | `DT_Classes` | `FST_ClassDefinition` |
   | `DT_Talents.csv` | `DT_Talents` | `FST_TalentDefinition` |
   | `DT_UnlockConditions.csv` | `DT_UnlockConditions` | `FST_UnlockCondition` |
   | `DT_Items.csv` | `DT_Items` | `FST_ItemDefinition` |
   | `DT_Shop_Starting.csv` | `DT_Shop_Starting` | `FST_ShopEntry` |
   | `DT_Continents.csv` | `DT_Continents` | `FST_ContinentDefinition` |

4. **Spot-check after import**, especially:
   - Array columns (`InnateTalentIDs`, `StartingTalentIDs`, `PrerequisiteTalentIDs`,
     `RestrictedToClassIDs`, etc.) - written as `(Value1,Value2)` in the CSV. If a row imports with
     an empty array where you expected values, open the row in the DataTable editor and re-enter
     it there directly (the GUI editor is authoritative regardless of CSV quirks).
   - `DT_Continents`' `TravelMapPosition` (an `FVector2D`, written as `(X=...,Y=...)`).
   - Any cell left blank on purpose (all `TSubclassOf<UGameplayEffect>` / `TSubclassOf<UGameplayAbility>`
     columns are blank in the shipped CSVs - see step 3, you fill these in after creating the
     Blueprints they point to).

If you ever edit a CSV and need to re-import into an existing DataTable, use the DataTable
editor's "Reimport" button rather than deleting/recreating the asset (recreating breaks any
existing references to it, like the GameMode's default pawn).

## 3. Author the required Blueprints

Every `TSubclassOf<UGameplayEffect>` and `TSubclassOf<UGameplayAbility>` referenced by the CSVs
above is left blank because Blueprint child classes/GameplayEffect assets can't be authored from
text. Create these under `Content/Abilities/` (or wherever you prefer) as **Blueprint children of
the matching C++ class**, then go back and fill in the corresponding CSV row / component default.

### GameplayEffects (Blueprint child of `UGameplayEffect`, no C++ needed)

| Asset | Purpose | Key settings |
|---|---|---|
| `GE_RaceMod_Human` / `_Dwarf` / `_Halfling` / `_Elf` | `FST_RaceDefinition::StatModifierEffect` | Infinite duration; Dwarf: +Poise modifier, -MoveSpeedMultiplier; Halfling: +MoveSpeedMultiplier, -MaxHealth; Elf: +MaxMana, -Poise; Human: no modifiers (still assign an empty GE for consistency, or leave blank). |
| `GE_ClassStart_Warrior` / `_Cleric` / `_Sorcerer` / `_Rogue` | `FST_ClassDefinition::StartingAttributesEffect` | Instant; set base Health/Stamina/Poise/Mana/AttackPower/Defense per class (e.g. Warrior high Health/Poise/AttackPower, Sorcerer high Mana/low Poise). |
| `GE_Stagger_State` | Referenced conceptually by `UExecCalc_Damage`/`UShadowGodsCoreAttributeSet` (the `State.Staggered` tag itself is applied in C++, but you likely want a duration-based GE that also blocks input while present) | Optional - the C++ already applies/refills poise and adds the tag; a GE here is only needed if you want a scripted stagger *duration* rather than "until next action". |
| `GE_IFrame_Dodge` | `UGA_Dodge::IFrameEffectClass` | Duration = `UGA_Dodge::DodgeDurationSeconds` (0.5s default); grants tag `State.Invulnerable`. |
| `GE_Guard_ShieldBlock` | `UGA_GuardStance::GuardEffectClass` | Infinite (removed explicitly by the ability); +Defense modifier; grant tag `State.Blocking` via **Ongoing Tag Requirements / Granted Tags**, or set it as the ability's `ActivationOwnedTags` instead (either works - see below). |
| `GE_Aura_Fire` / `GE_Aura_Water` | `UGA_CombatAura::AuraEffectClass` (set on each Blueprint child ability) | Fire: periodic self-damage-buff tag or AttackPower modifier; Water: periodic Health regen. |
| `GE_Heal_LayOnHands` | `UGA_TargetedHeal::HealEffectClass` | Instant; Health modifier, magnitude calculation type **Set by Caller**, tag `Data.Heal.Base`. |
| `GE_Stealth_ShadowStep` | `UGA_ShortTeleportStealth::StealthEffectClass` | Short duration; grants a stealth tag (add your own, e.g. `State.Stealth` - not wired into AI perception ignoring yet, that's a follow-up). |
| `GE_Ward_DivineIntervention` | `UGA_DivineWard::WardEffectClass` | Short duration; grants tag `State.Invulnerable` (same mechanism as dodge i-frames). |
| `GE_Beastform_Buff` | `UGA_BeastformTransform::BeastformEffectClass` | Duration overridden at runtime by the ability; AttackPower/MoveSpeedMultiplier buff; optionally a periodic Health drain to match the source lore's HP-cost beast form. |
| `GE_PhaseTwo_Beastkin` | `AShadowGodsEnemy_Beastkin::PhaseTwoEffectClass` | Infinite; AttackPower/MoveSpeedMultiplier buff representing "Fury Bestial". |
| `GE_DefaultAttributes_Undead` / `_Beastkin` / `_CultistCaster` | `AShadowGodsEnemyCharacterBase::DefaultAttributesEffect` (per archetype) | Instant; set each archetype's base Health/Poise/AttackPower/Defense per `GDD/bestiary.md`. |

The `Data.Damage.Base` / `Data.Damage.PoiseBase` / `Data.Heal.Base` Set-by-Caller tags used above
are registered as native tags in `Source/ShadowGods/Private/ShadowGodsGameplayTags.cpp`, so they
show up in the GE editor's tag picker. Quest/world-event tags used by `DT_UnlockConditions.csv`
(`Quest_*`, `Event_*`) are registered in `Config/DefaultGameplayTags.ini` - add new ones there
when you add unlock-condition rows, or the condition can never pass.

### GameplayAbility Blueprints (children of the matching `UGA_*` C++ class)

Create one per talent row in `DT_Talents.csv` that has a non-empty "purpose" (see
`GDD/classes-and-talents.md`): `BP_GA_HeavySlash` (parent `UGA_MeleeStrike`), `BP_GA_ShieldBash`
(parent `UGA_MeleeStrike`, high `PoiseDamageBase`), `BP_GA_ShieldBlock` (parent
`UGA_GuardStance`), `BP_GA_AuraOfFire` / `BP_GA_AuraOfWater` (parent `UGA_CombatAura`),
`BP_GA_SmiteEcho` (parent `UGA_MeleeStrike`), `BP_GA_LayOnHands` (parent `UGA_TargetedHeal`),
`BP_GA_Wings` (parent `UGA_TemporaryFlight`), `BP_GA_DivineIntervention` (parent `UGA_DivineWard`),
`BP_GA_InvokeDeva` (parent `UGA_SummonAlly`), `BP_GA_ArcaneBolt` (parent `UGA_RangedBolt`),
`BP_GA_ShadowStep` (parent `UGA_ShortTeleportStealth`), `BP_GA_BeastformShift` (parent
`UGA_BeastformTransform`), and `BP_GA_Enemy_ForbiddenBolt` (parent `UGA_RangedBolt`, used by the
Cultist Warlock, not by a talent row). For each: set `DamageEffectClass` (where applicable) to a
shared `GE_Damage` GameplayEffect whose only job is routing through `UExecCalc_Damage` (Instant,
one Custom Execution Calculation modifier pointing at `UExecCalc_Damage`, no other modifiers), set
the ability-specific `*EffectClass` property from the table above, and set `AbilityTags` /
`ActivationOwnedTags` (e.g. `BP_GA_ShieldBlock` → `ActivationOwnedTags = State.Blocking`).

Then go back into `DT_Talents` and fill each row's `GrantedAbilityClass` with the matching
Blueprint.

## 4. Character/enemy Blueprints and the GameMode

1. Create `BP_ShadowGodsPlayerCharacter` (parent `AShadowGodsPlayerCharacter`), assign a
   skeletal mesh once you have one (a capsule is fine for now), and set `DodgeAbilityClass` to
   `BP_GA_Dodge` (parent `UGA_Dodge`, with `IFrameEffectClass = GE_IFrame_Dodge`).
2. Update `AShadowGodsGameMode`'s `DefaultPawnClass` to `BP_ShadowGodsPlayerCharacter` (either via
   a `BP_ShadowGodsGameMode` Blueprint child, or a small C++ edit - either is fine).
3. Create `BP_Enemy_Undead` / `BP_Enemy_Beastkin` / `BP_Enemy_CultistCaster` (parents:
   `AShadowGodsEnemy_Undead`, `AShadowGodsEnemy_Beastkin`, `AShadowGodsEnemy_CultistCaster`),
   assign each one's `DefaultAttributesEffect`, `DodgeAbilityClass` (enemies can skip dodge by
   leaving it unset), and (Beastkin only) `PhaseTwoEffectClass`.
4. Create one AI Controller Blueprint per archetype (parent `AShadowGodsAIControllerBase`),
   assign each one's `BehaviorTreeAsset` once you've built the trees (see
   `Game/Docs/behavior-trees-spec.md`), and set each enemy Blueprint's `AIControllerClass`
   accordingly.
