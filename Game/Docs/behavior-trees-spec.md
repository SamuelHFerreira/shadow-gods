# Behavior Tree specs

**Optional.** Enemies are driven by the native combat brain in `AShadowGodsAIControllerBase`
(target acquisition with line of sight, range-based attack selection, attack tokens that limit how
many enemies swing at one player, leashing and reset) whenever its `BehaviorTreeAsset` is empty -
which is the default, so the slice needs no AI assets. Set `BehaviorTreeAsset` on an AI controller
Blueprint to take over with a tree; the controller keeps `TargetActor`/`IsEngaged` up to date for it.

Behavior Trees and Blackboards are visual graph assets (`.uasset`) - they can't be authored from
text, so this is a node-by-node spec to build in the editor. All three trees share one Blackboard.

## `BB_EnemyCommon` (Blackboard, `Content/AI/Blackboards/`)

| Key | Type | Set by |
|---|---|---|
| `TargetActor` | Object (Actor) | `AShadowGodsAIControllerBase::OnTargetPerceptionUpdated` (C++, already wired) |
| `IsEngaged` | Bool | same |
| `HomeLocation` | Vector | a "Run Behavior Tree" or BT Service on `BeginPlay`, capturing spawn location, for returning after losing a target |

## `BT_Undead` (`Content/AI/BehaviorTrees/`, root Blackboard = `BB_EnemyCommon`)

```
Root
└─ Selector
   ├─ Sequence (guarded by IsEngaged == true)
   │  ├─ BTTask_MoveTo (TargetActor)
   │  └─ BTTask_ActivateAbilityByInputID (LightAttack) [in range decorator]
   └─ Sequence (guarded by IsEngaged == false)
      └─ BTTask_MoveTo (HomeLocation)
```

`BTTask_ActivateAbilityByInputID` doesn't exist as an engine-stock node - create a small
`UBTTask_BlueprintBase` (or a tiny C++ `UBTTaskNode`) that calls
`AbilitySystemComponent->AbilityLocalInputPressed(static_cast<int32>(EShadowGodsAbilityInputID::LightAttack))`
on the controlled pawn, mirroring what `AShadowGodsPlayerCharacter::OnLightAttackPressed` does for
players. This one helper task is reused by all three trees below.

## `BT_Beastkin` (elite, phase-aware)

Same overall shape as `BT_Undead`, but wrap the "Sequence (guarded by IsEngaged)" branch in a
**Decorator: Blackboard "HealthPercent" < 0.5** switch (add a `HealthPercent` float Blackboard key,
updated by a BT Service polling the pawn's Health/MaxHealth each tick) so Phase 2 can use a more
aggressive branch (e.g. shorter cooldown between `BTTask_ActivateAbilityByInputID` calls, or an
`Ability2` combat-aura activation before attacking). The actual "Fury Bestial" stat buff is applied
once in C++ (`AShadowGodsEnemy_Beastkin::HandleHealthChanged`) - the BT only needs to *behave*
differently once buffed, it doesn't need to trigger the buff itself.

```
Root
└─ Selector
   ├─ Sequence (guarded by IsEngaged == true)
   │  ├─ Selector
   │  │  ├─ Sequence (guarded by HealthPercent < 0.5)   ; Phase 2
   │  │  │  ├─ BTTask_MoveTo (TargetActor)
   │  │  │  └─ BTTask_ActivateAbilityByInputID (LightAttack)  [shorter cooldown via a lower Wait between retries]
   │  │  └─ Sequence                                     ; Phase 1
   │  │     ├─ BTTask_MoveTo (TargetActor)
   │  │     └─ BTTask_ActivateAbilityByInputID (LightAttack)
   └─ Sequence (guarded by IsEngaged == false)
      └─ BTTask_MoveTo (HomeLocation)
```

## `BT_CultistCaster` (ranged, kiting)

```
Root
└─ Selector
   ├─ Sequence (guarded by IsEngaged == true)
   │  ├─ BTTask_MaintainRange (TargetActor, PreferredRange ~ 1200-2000 uu)  ; custom task, moves
   │  │                                                                     away if too close,
   │  │                                                                     closer if too far
   │  └─ BTTask_ActivateAbilityByInputID (LightAttack)   ; bound to BP_GA_Enemy_ForbiddenBolt
   └─ Sequence (guarded by IsEngaged == false)
      └─ BTTask_MoveTo (HomeLocation)
```

`BTTask_MaintainRange` also doesn't exist as a stock node - a small Blueprint task comparing
distance-to-`TargetActor` against a designer-set range and issuing a `MoveTo` toward/away from it
covers this.

## AI Controller wiring

Each enemy archetype needs its own AI Controller Blueprint (parent
`AShadowGodsAIControllerBase`) with `BehaviorTreeAsset` set to the matching tree above, and its
own enemy character Blueprint's `AIControllerClass` pointing at it - see
`Game/Docs/data-import-guide.md` section 4.
