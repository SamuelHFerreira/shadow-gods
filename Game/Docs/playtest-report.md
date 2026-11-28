# Playtest report: can a usual player finish the vertical slice?

**Short answer: yes.** On Easy, every simulated player profile - including a "button masher"
who reads only 15% of enemy telegraphs - finished the whole slice with every class, and only one
combination died at all (a masher Sorcerer, once in two of its three runs). Normal is finished by every profile with every class except one
combination (a button-masher playing the Rogue, which has no shield, can't get past the Barrow
Warden); Hard separates players properly - average and skilled players finish it, mashers mostly
don't.

## Method

There are no hand-authored assets yet, so "playing" means the autoplay bot
(`UShadowGodsAutoPlayComponent`, see `playing-and-testing.md`): it plays through the same inputs
a person uses - movement, attack/block/dodge/potion presses, interact, lock-on - follows the
HUD's quest tracker, shops, rests and spends talent points. Four player profiles model people,
not perfect play:

| Profile | Reaction | Reads a telegraph | Badly timed | Greed | Heal discipline |
|---|---|---|---|---|---|
| masher | 0.60 s | 15% | 50% | 60% | 20% |
| novice | 0.45 s | 55% | 35% | 35% | 40% |
| average | 0.33 s | 75% | 20% | 20% | 70% |
| skilled | 0.25 s | 92% | 8% | 5% | 90% (also does the side quests) |

Each cell below is 3 seeded full playthroughs (Human race), 144 in total, run on commit `e125d00`, run headless with
a fixed 30 fps timestep; a run that hasn't finished after 40 minutes of game time counts as not
finished. Regenerate with:
`python Tools/run_playtests.py --engine <UE_5.8> --difficulty easy normal hard --profile masher novice average skilled --class Class_Warrior Class_Cleric Class_Sorcerer Class_Rogue --seeds 1 2 3 --markdown report.md`

## Results

| Difficulty | Player | Class | Finished | Deaths (avg / max) | Minutes (avg) | Final level |
|---|---|---|---|---|---|---|
| Easy | masher | Cleric | 3/3 | 0.0 / 0 | 3.2 | 7.0 |
| Easy | masher | Rogue | 3/3 | 0.0 / 0 | 2.7 | 7.0 |
| Easy | masher | Sorcerer | 3/3 | 0.7 / 1 | 5.6 | 7.0 |
| Easy | masher | Warrior | 3/3 | 0.0 / 0 | 2.7 | 7.0 |
| Easy | novice | Cleric | 3/3 | 0.0 / 0 | 3.7 | 7.0 |
| Easy | novice | Rogue | 3/3 | 0.0 / 0 | 3.1 | 7.0 |
| Easy | novice | Sorcerer | 3/3 | 0.0 / 0 | 4.5 | 7.0 |
| Easy | novice | Warrior | 3/3 | 0.0 / 0 | 3.3 | 7.0 |
| Easy | average | Cleric | 3/3 | 0.0 / 0 | 4.2 | 7.0 |
| Easy | average | Rogue | 3/3 | 0.0 / 0 | 4.0 | 7.0 |
| Easy | average | Sorcerer | 3/3 | 0.0 / 0 | 5.8 | 7.0 |
| Easy | average | Warrior | 3/3 | 0.0 / 0 | 3.6 | 7.0 |
| Easy | skilled | Cleric | 3/3 | 0.0 / 0 | 6.3 | 8.0 |
| Easy | skilled | Rogue | 3/3 | 0.0 / 0 | 6.3 | 8.0 |
| Easy | skilled | Sorcerer | 3/3 | 0.0 / 0 | 8.1 | 8.0 |
| Easy | skilled | Warrior | 3/3 | 0.0 / 0 | 4.8 | 8.0 |
| Normal | masher | Cleric | 3/3 | 4.7 / 10 | 9.2 | 6.0 |
| Normal | masher | Rogue | 0/3 | 40.7 / 42 | 40.0 | 4.0 |
| Normal | masher | Sorcerer | 3/3 | 1.0 / 2 | 5.6 | 6.0 |
| Normal | masher | Warrior | 3/3 | 3.0 / 6 | 6.5 | 6.0 |
| Normal | novice | Cleric | 3/3 | 1.7 / 3 | 7.4 | 6.0 |
| Normal | novice | Rogue | 3/3 | 2.0 / 3 | 6.9 | 6.0 |
| Normal | novice | Sorcerer | 3/3 | 1.0 / 2 | 6.8 | 6.0 |
| Normal | novice | Warrior | 3/3 | 0.7 / 1 | 5.0 | 6.0 |
| Normal | average | Cleric | 3/3 | 1.0 / 2 | 8.2 | 6.0 |
| Normal | average | Rogue | 3/3 | 2.0 / 4 | 9.6 | 6.0 |
| Normal | average | Sorcerer | 3/3 | 1.7 / 3 | 8.8 | 6.0 |
| Normal | average | Warrior | 3/3 | 0.3 / 1 | 5.6 | 6.0 |
| Normal | skilled | Cleric | 3/3 | 0.7 / 1 | 11.8 | 7.0 |
| Normal | skilled | Rogue | 3/3 | 1.3 / 2 | 14.9 | 6.0 |
| Normal | skilled | Sorcerer | 3/3 | 1.3 / 2 | 12.0 | 6.0 |
| Normal | skilled | Warrior | 3/3 | 0.7 / 2 | 8.1 | 6.0 |
| Hard | masher | Cleric | 0/3 | 52.0 / 58 | 40.0 | 3.3 |
| Hard | masher | Rogue | 0/3 | 52.7 / 53 | 40.0 | 3.0 |
| Hard | masher | Sorcerer | 3/3 | 3.0 / 5 | 8.6 | 6.0 |
| Hard | masher | Warrior | 0/3 | 47.7 / 50 | 40.0 | 4.0 |
| Hard | novice | Cleric | 3/3 | 27.7 / 32 | 33.5 | 6.0 |
| Hard | novice | Rogue | 1/3 | 27.0 / 35 | 35.0 | 4.7 |
| Hard | novice | Sorcerer | 3/3 | 0.7 / 1 | 7.9 | 6.0 |
| Hard | novice | Warrior | 2/3 | 22.3 / 29 | 32.3 | 5.3 |
| Hard | average | Cleric | 3/3 | 8.3 / 13 | 15.8 | 6.0 |
| Hard | average | Rogue | 3/3 | 6.3 / 8 | 16.0 | 6.0 |
| Hard | average | Sorcerer | 3/3 | 1.3 / 2 | 9.7 | 6.0 |
| Hard | average | Warrior | 3/3 | 5.3 / 6 | 11.8 | 6.0 |
| Hard | skilled | Cleric | 3/3 | 2.7 / 5 | 20.2 | 7.0 |
| Hard | skilled | Rogue | 2/3 | 10.0 / 12 | 28.2 | 6.0 |
| Hard | skilled | Sorcerer | 3/3 | 1.7 / 2 | 16.1 | 6.0 |
| Hard | skilled | Warrior | 3/3 | 2.3 / 6 | 12.6 | 6.0 |

Reading it:

- **Easy: 48/48 finished, essentially deathless.** The only deaths: a masher Sorcerer died once in
  two of three runs. A full playthrough takes 3-8 minutes of game time.
- **Normal: 45/48.** Typical players die 0-3 times. The three failures are all the masher Rogue:
  with no shield and 15% of telegraphs read, the Barrow Warden's cleave wins.
- **Hard: 32/48.** Average and skilled players finish (one skilled Rogue run was trapped under the
  Duskwatch ramp - fixed after this matrix, see below); novices finish with Cleric and Sorcerer
  but mostly not with Warrior or Rogue; mashers only finish as a Sorcerer.
- **Class balance:** the Sorcerer is the safest class at every difficulty (ranged kiting), the
  Rogue the most demanding. Both are deliberate design directions, but the Sorcerer is clearly
  stronger than intended on Hard - the main open balance item.

## What the playtests found (and what was fixed)

Running the game end to end surfaced problems no code review had:

| Found by | Problem | Fix |
|---|---|---|
| First headless run | No navmesh was ever generated (`bWholeWorldNavigable` isn't configurable in UE 5.8), so AI and players' pathing walked into walls | `UShadowGodsNavigationSystem` registers the runtime level's bounds |
| Automation test | Single-value array cells in `DT_Talents.csv` imported as empty arrays: every talent prerequisite was ignored | CSV fixed, array-cell test added |
| Class matrix | The Sorcerer could never finish the Beast Hunt: kiting the boss past its leash fully healed it | Bosses leash farther and keep their wounds |
| Class matrix | A 40-poise Rogue was staggered by every Barrow Warden cleave | Rogue tuning |
| Multiplayer test | Potions and heals never applied on network clients (client-side ability end cancelled the server's) | Timed abilities end on the server |
| Multiplayer test | Clients ignored every movement correction (runtime floors were Movable, so positions were sent relative to an actor clients couldn't resolve) | Runtime geometry is Static |
| Multiplayer test | `EncounterID` wasn't replicated | Replicated |
| Rendered runs | Shadowed faces rendered pure black; the camera hid the enemy behind the character | Fill light and sky ambient; over-the-shoulder camera |
| Final matrix | Backpedalling out-paced every melee enemy, so a masher Sorcerer cleared Hard | Melee enemies sprint after a target that opens a gap; Arcane Bolt trimmed |
| Final matrix | A run was trapped under the Duskwatch ramp (a thin slab with open sides) for 33 minutes | The ramp is a solid wedge |
| Playtest review | Shop weapons/armour, two Rogue talents and the Stamina Tonic did nothing | Item effects with auto-equip, Backstab, Poison Blade, usable tonic |
| Agent-voiced NPC test | On a network client the bot never left the start menu (it closed it with `CloseMenu`, which deliberately ignores that menu), so the shop never opened and it re-greeted the Trader every 1.5 s | The bot answers the start menu with the number keys, like a player |

## Limitations

- These are simulated players. They model human reaction and judgement, but they never get
  lost, misread the map or forget the controls; real first-time players will take longer than
  the times above (the bot takes no time to read dialogue or explore).
- Network clients don't build a navmesh (enemy AI runs on the server and is unaffected; the bot
  on a client uses the level's fallback routes).
- The Anthropic API call itself wasn't exercised (no key in the test environment). The rest of the
  LLM dialogue pipeline was, with agents in place of the model (see below).

## NPC dialogue, voiced by agents

Setup, in `agent-npc-test-mode.md`:
- An isolated Control Plane in `agent-bridge` mode.
- One Claude subagent per NPC, playing Eric's Herald and the Millhaven Trader on the same Haiku
  model class as production.
- A dedicated server and an autoplay client (average Warrior, Easy) that waits for replies.

The run completed with 0 deaths in 237 s. All 3 dialogue requests were answered in 4.5-6.8 s:
- The Control Plane checked the server's secret, built the prompt, kept the conversation in memory
  and returned the line.
- Each line reached the client's HUD.
- None was flagged by the preamble checks.

What the transcript shows about the dialogue design (the agents flagged the same points):

1. **Authored and LLM lines don't know about each other.**
   - The Herald's authored quest line ("So you are the one the old roads whisper about... Prove
     yourself") is followed by an LLM line asking the player what brought them to his attention.
   - After the authored revelation that the king is cursed and the throne is offered, the LLM line
     asks "do you know what the sky is doing above us?", because the persona still says to hide the
     curse.
   - The model never sees what the NPC just said, and the persona has no post-audience state.
2. **Scene context is raw ids without status.** `Quest_HeraldSummons, Quest_SunkenField, ...` are
   completed quests, but nothing says so, and `World.Eric.Cursed` has no matching lore. Both
   agents answered generically.
3. **"Hello." is the only player line, and every interaction sends one.** A shopping trip greets the
   Trader again each visit. In the buggy first run that was 20 times, and the Trader grew rude.
   Each greeting is a paid API call in production.
4. **The quest system's reminder is spoken as the NPC.** Interacting with the Trader shows "Your
   task is not yet done. Return to Eric's Herald..." with the Trader as the speaker.
