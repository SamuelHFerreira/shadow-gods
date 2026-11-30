"""Unit tests for gdd_to_csv.py.

Run from the repository root:  python3 -m unittest discover -s Game/Tools -p "test_gdd_to_csv.py"
"""
import contextlib
import csv
import io
import re
import tempfile
import textwrap
import unittest
from pathlib import Path

import gdd_to_csv as g

REPO = Path(__file__).resolve().parents[2]
CONTINENTS = REPO / "GDD" / "continents"

HEADER = "| QuestID | DisplayName | ObjectiveText | Prereqs | ObjectiveType | Target | Count | Location | Restrictions | Rewards | CompletionText |\n|---|---|---|---|---|---|---|---|---|---|---|\n"

DOC = textwrap.dedent("""\
    # `Continent_Test` - a test continent

    ## Quests

    ### Main thread: the Test

    """) + HEADER + textwrap.dedent("""\
    | `Quest_T_Arrive` | Arrived | Step off the *Lantern Gale* at the quay. | (`Quest_WM_LongLanes`) | TalkToNpc | `npc_test_clerk` | 1 | `POI_TestQuay` | — | 250 XP, 40 g | "Welcome, stranger." |
    | `Quest_T_Boss` | The Boss | Kill the boss, quickly. | (`Quest_T_Arrive`) | KillEnemyType | `Enemy_TestBoss` | 1 | `POI_TestArena` | — | 1,200 XP, 150 g, 1 TP, `Talent_Shared_Test`, `Event_T_BossDead` | |

    Design notes:
    - The boss is slow. Completing it closes the faction rows the player never took (`needs: Choice`).

    ### Side storylines

    #### 1. Factions (choice)

    """) + HEADER + textwrap.dedent("""\
    | `Quest_T_Factions` | Factions | Hear the council. | (`Quest_T_Arrive`) | TalkToNpc | `npc_test_council` | 1 | `POI_TestHall` | — | 40 XP | "Choose." |
    | `Quest_T_SideA` | Side A | Back A. | (`Quest_T_Factions`) | TalkToNpc | `npc_test_a` | 1 | `POI_TestHall` | — | 200 XP, 50 g, `Event_T_A` | "A it is." |
    | `Quest_T_SideB` | Side B | Back B. | (`Quest_T_Factions`) | TalkToNpc | `npc_test_b` | 1 | `POI_TestHall` | — | 200 XP, 50 g, `Event_T_B` | "B it is." |
    | `Quest_T_SideC` | Side C | Back C. | (`Quest_T_Factions`) | TalkToNpc | `npc_test_c` | 1 | `POI_TestHall` | — | 200 XP, 50 g, `Event_T_C` | "C it is." |

    Notes: `needs: Choice` (completing one closes the other two). The consequences (`needs: WorldVariant`):

    | Winner | What changes |
    |---|---|
    | A | Prices up |

    #### 2. The Escort

    """) + HEADER + textwrap.dedent("""\
    | `Quest_T_EscortAsk` | The Escort | Hear Pim out. | (`Quest_T_Arrive`) | TalkToNpc | `npc_test_pim` | 1 | `POI_TestHall` | — | 40 XP | "Ride with me." |
    | `Quest_T_EscortRide` | The Escort | Drive off the ambush. | (`Quest_T_EscortAsk`) | KillEncounter | `Encounter_T_Ambush` | 3 | `POI_TestRail` | — | 200 XP | |
    | `Quest_T_GiftA` | The Escort | Give it to A. | (`Quest_T_EscortRide`) | TalkToNpc | `npc_test_a` | 1 | `POI_TestHall` | — | 60 XP, `Item_TestCake` x3 | "Thanks, *truly*." |
    | `Quest_T_GiftB` | The Escort | Or give it to B. | (`Quest_T_EscortRide`) | TalkToNpc | `npc_test_b` | 1 | `POI_TestHall` | — | 60 XP, 110 g | "'Lovely. That'll do.'" |

    Notes: `needs: Escort` (Pim rides the car; until Escort exists the ride row is a plain KillEncounter).
    `needs: Choice` between the last two rows.

    #### 3. Explicit cells, AnyOf and a promotion

    """) + HEADER + textwrap.dedent("""\
    | `Quest_T_Sworn` | Sworn | Swear. | `Quest_T_Boss` | TalkToNpc | `npc_test_king` | 1 | `POI_TestArena` | — (`needs: Choice`: excludes `Quest_T_Refused`) | 600 XP, 200 g, 1 TP; sets `Event_T_Sworn` | "'Sworn.' He laughs. 'Go.'" |
    | `Quest_T_Refused` | Refused | Refuse. | `Quest_T_Boss` | TalkToNpc | `npc_test_steward` | 1 | `POI_TestHall` | — (`needs: Choice`: excludes `Quest_T_Sworn`) | 150 XP | |
    | `Quest_T_Answer` | Answer | Answer the king. | `Quest_T_Sworn` or `Quest_T_Refused` (`needs: AnyOf`) | TalkToNpc | `npc_test_king` | 1 | `POI_TestArena` | — | 100 XP | "Either way." |
    | `Quest_Run_Test` | Promotion | Warrior: be promoted. | (`Quest_T_Arrive`) | TalkToNpc | `npc_test_smith` | 1 | `POI_TestHall` | (`Class_Warrior`) | 300 XP, 1 TP, `Class_Runesmith` | "Stand, Runesmith." |
    """)


def run(text=DOC, **kwargs):
    with tempfile.TemporaryDirectory() as folder:
        doc = Path(folder) / "continent-99-test.md"
        doc.write_text(text, encoding="utf-8")
        return g.convert([doc], **kwargs)


def rows_of(result):
    return {row["QuestID"]: row for row in csv.DictReader(io.StringIO(g.to_csv(result)))}


def messages(result, level):
    return [str(issue) for issue in result.issues if issue.level == level]


class CellTests(unittest.TestCase):
    def test_rewards(self):
        self.assertEqual(g.parse_rewards("600 XP, 200 g, 1 TP, `Talent_Shared_FetterKey`, `Event_AV_FettersRekeyable`"),
                         {"xp": 600, "gold": 200, "tp": 1, "item": "", "item_count": 0, "talent": "Talent_Shared_FetterKey",
                          "class": "", "event": "Event_AV_FettersRekeyable"})
        rewards = g.parse_rewards("120 XP, 150 g, `Item_EmberDraught` x3; sets `Event_SW_UnkeptBetrayed`")
        self.assertEqual((rewards["item"], rewards["item_count"], rewards["event"]), ("Item_EmberDraught", 3, "Event_SW_UnkeptBetrayed"))
        self.assertEqual(g.parse_rewards("`Item_AshMask`")["item_count"], 1)
        self.assertEqual(g.parse_rewards("300 XP, 1 TP, `Class_Runesmith`")["class"], "Class_Runesmith")
        self.assertEqual(g.parse_rewards("1,200 XP, 40 gold")["xp"], 1200)
        self.assertEqual(g.parse_rewards("1,200 XP, 40 gold")["gold"], 40)
        self.assertEqual(g.parse_rewards("—")["xp"], 0)
        with self.assertRaisesRegex(g.CellError, "more than one item"):
            g.parse_rewards("`Item_A` x1, `Item_B` x2")
        with self.assertRaisesRegex(g.CellError, "cannot read 'a hug'"):
            g.parse_rewards("50 XP and a hug")

    def test_prerequisites(self):
        self.assertEqual(g.id_list("(`Quest_A`)", "Prereqs"), (["Quest_A"], set()))
        self.assertEqual(g.id_list("`Quest_A`, `Quest_B`", "Prereqs")[0], ["Quest_A", "Quest_B"])
        self.assertEqual(g.id_list("—", "Prereqs"), ([], set()))
        rest, needs = g.take_needs("`Quest_A` or `Quest_B` (`needs: AnyOf`)")
        self.assertEqual(needs, [("AnyOf", "")])
        self.assertEqual(g.id_list(rest, "Prereqs"), (["Quest_A", "Quest_B"], {"or"}))
        with self.assertRaisesRegex(g.CellError, "not an ID"):
            g.id_list("after the boss", "Prereqs")

    def test_restrictions_and_needs_markers(self):
        rest, needs = g.take_needs("— (`needs: Choice`: excludes `Quest_SW_Refusal`)")
        self.assertEqual(rest, "—")
        self.assertEqual(needs, [("Choice", "excludes `Quest_SW_Refusal`")])
        self.assertEqual(g.take_needs("— (`needs: Yield`)"), ("—", [("Yield", "")]))
        self.assertEqual(g.array(g.id_list("(`Class_Warrior`)", "Restrictions")[0]), "(Class_Warrior)")

    def test_text_cells(self):
        self.assertEqual(g.completion_text('"Welcome, stranger."'), "Welcome, stranger.")
        self.assertEqual(g.completion_text("\"'Sworn. I didn't flinch.'\""), "Sworn. I didn't flinch.")
        self.assertEqual(g.completion_text("\"'You knocked.' He slides it over. 'Read it.'\""),
                         "'You knocked.' He slides it over. 'Read it.'")
        self.assertEqual(g.completion_text('A girl walks. "They don\'t drown," he says.'),
                         'A girl walks. "They don\'t drown," he says.')
        self.assertEqual(g.completion_text("—"), "")
        self.assertEqual(g.clean_text("Board the *Full Measure* and **run**; `npc_x`"), "Board the Full Measure and run; npc_x")


class ConvertTests(unittest.TestCase):
    def scratch(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        return Path(folder.name)

    def test_header_matches_dt_quests(self):
        with open(g.DT_QUESTS, encoding="utf-8", newline="") as handle:
            header = next(csv.reader(handle))
        result = run()
        self.assertEqual(result.header, header)
        self.assertEqual(g.to_csv(result).splitlines()[0], ",".join(header))
        self.assertTrue(set(g.DEFAULT_HEADER) <= set(header))

    def test_rows_and_columns(self):
        rows = rows_of(run(new_columns=True))
        self.assertEqual(list(rows)[:3], ["Quest_T_Arrive", "Quest_T_Boss", "Quest_T_Factions"])
        arrive, boss = rows["Quest_T_Arrive"], rows["Quest_T_Boss"]
        self.assertEqual(arrive["Name"], "Quest_T_Arrive")
        self.assertEqual(arrive["PrerequisiteQuestIDs"], "(Quest_WM_LongLanes)")
        self.assertEqual(arrive["ObjectiveText"], "Step off the Lantern Gale at the quay.")
        self.assertEqual(arrive["CompletionText"], "Welcome, stranger.")
        self.assertEqual((arrive["bOptional"], arrive["bEndsVerticalSlice"]), ("False", "False"))
        self.assertEqual((boss["RewardExperience"], boss["RewardCurrency"], boss["RewardTalentPoints"]), ("1200", "150", "1"))
        self.assertEqual((boss["RewardTalentID"], boss["CompletionWorldEventID"]), ("Talent_Shared_Test", "Event_T_BossDead"))
        self.assertEqual((boss["RewardItemID"], boss["RewardItemCount"], boss["CompletionText"]), ("", "0", ""))
        self.assertEqual(rows["Quest_T_SideA"]["bOptional"], "True")
        self.assertEqual((rows["Quest_T_GiftA"]["RewardItemID"], rows["Quest_T_GiftA"]["RewardItemCount"]), ("Item_TestCake", "3"))
        self.assertEqual(rows["Quest_T_GiftA"]["CompletionText"], "Thanks, truly.")
        self.assertEqual(rows["Quest_T_GiftB"]["CompletionText"], "Lovely. That'll do.")
        promotion = rows["Quest_Run_Test"]
        self.assertEqual((promotion["RestrictedToClassIDs"], promotion["RewardClassID"]), ("(Class_Warrior)", "Class_Runesmith"))

    def test_choice_groups(self):
        result = run(new_columns=True)
        rows = rows_of(result)
        self.assertEqual(rows["Quest_T_SideA"]["ExclusiveWithQuestIDs"], "(Quest_T_SideB,Quest_T_SideC)")
        self.assertEqual(rows["Quest_T_SideC"]["ExclusiveWithQuestIDs"], "(Quest_T_SideA,Quest_T_SideB)")
        self.assertEqual(rows["Quest_T_Factions"]["ExclusiveWithQuestIDs"], "")
        self.assertEqual(rows["Quest_T_GiftA"]["ExclusiveWithQuestIDs"], "(Quest_T_GiftB)")
        self.assertEqual(rows["Quest_T_Sworn"]["ExclusiveWithQuestIDs"], "(Quest_T_Refused)")
        self.assertEqual(rows["Quest_T_Refused"]["ExclusiveWithQuestIDs"], "(Quest_T_Sworn)")
        hows = {tuple(ids): how for ids, how, _ in result.choice_groups}
        self.assertIn("3 as the notes say", hows[("Quest_T_SideA", "Quest_T_SideB", "Quest_T_SideC")])
        self.assertIn("last 2 rows", hows[("Quest_T_GiftA", "Quest_T_GiftB")])
        self.assertIn("excludes", hows[("Quest_T_Sworn", "Quest_T_Refused")])
        # The main thread's note names no group: reported, never guessed.
        self.assertTrue(any("Main thread: the Test" in m and "no group of rows fits" in m for m in messages(result, "warning")))

    def test_choice_names_in_the_notes(self):
        doc = DOC.replace("`needs: Choice` between the last two rows.", "`needs: Choice` between `Quest_T_GiftA` and `Quest_T_GiftB`.")
        result = run(doc)
        self.assertTrue(any(how == "named in the notes" and ids == ["Quest_T_GiftA", "Quest_T_GiftB"]
                            for ids, how, _ in result.choice_groups))

    def test_one_way_closing(self):
        # Ashveil's Weighing: the closer by its DisplayName, the closed rows by their quoted title.
        doc = DOC.replace("| `Quest_T_Boss` | The Boss |", "| `Quest_T_Boss` | The Weighing |").replace(
            "- The boss is slow. Completing it closes the faction rows the player never took (`needs: Choice`).",
            "- The monarch is whoever the player backed in \"Side\"; \"Nobody\" if none. Completing the Weighing\n"
            "  closes the Side rows the player never took (`needs: Choice`).")
        for side in ("A", "B", "C"):
            doc = doc.replace(f"| `Quest_T_Side{side}` | Side {side} |", f"| `Quest_T_Side{side}` | Side |")
        result = run(doc)
        rows = rows_of(result)
        self.assertEqual(rows["Quest_T_Boss"]["ClosesQuestIDs"], "(Quest_T_SideA,Quest_T_SideB,Quest_T_SideC)")
        self.assertEqual(rows["Quest_T_SideA"]["ClosesQuestIDs"], "")
        self.assertEqual(rows["Quest_T_Boss"]["ExclusiveWithQuestIDs"], "")    # one way: no exclusion
        self.assertEqual(rows["Quest_T_SideA"]["ExclusiveWithQuestIDs"], "(Quest_T_SideB,Quest_T_SideC)")
        self.assertEqual([(c, how) for c, _, how, _ in result.closings], [("Quest_T_Boss", 'the rows titled "Side"')])
        self.assertFalse(any("Main thread" in m for m in messages(result, "warning")))

    def test_one_way_closing_by_quest_ids(self):
        doc = DOC.replace("Completing it closes the faction rows the player never took",
                          "Completing `Quest_T_Boss` closes `Quest_T_SideA` and `Quest_T_SideB`")
        result = run(doc)
        self.assertEqual(rows_of(result)["Quest_T_Boss"]["ClosesQuestIDs"], "(Quest_T_SideA,Quest_T_SideB)")
        self.assertEqual(result.closings[0][2], "named in the notes")

    def test_symmetric_wording_is_not_a_closing(self):
        result = run()
        self.assertEqual(result.closings, [])                               # "completing one closes the other two"
        self.assertTrue(all(row["ClosesQuestIDs"] == "" for row in rows_of(result).values()))

    def test_any_of(self):
        rows = rows_of(run(new_columns=True))
        self.assertEqual((rows["Quest_T_Answer"]["PrerequisiteQuestIDs"], rows["Quest_T_Answer"]["AnyPrerequisiteQuestIDs"]),
                         ("", "(Quest_T_Sworn,Quest_T_Refused)"))

    def old_header(self):
        """DT_Quests.csv's header before P0-B added its columns."""
        header = self.scratch() / "DT_Quests.csv"
        header.write_text(",".join(g.BASE_HEADER) + "\n")
        return header

    def test_without_new_columns(self):
        result = run(header_from=self.old_header())
        rows = rows_of(result)
        self.assertNotIn("ExclusiveWithQuestIDs", result.header)
        self.assertNotIn("Quest_T_Answer", rows)                       # AnyOf alone would activate at start
        self.assertTrue(any("Quest_T_Answer" in m and "row dropped" in m for m in messages(result, "error")))
        self.assertIn("Quest_T_SideA", rows)
        self.assertTrue(any("Quest_T_SideA excludes" in m and "--new-columns" in m for m in messages(result, "warning")))
        added = run(header_from=self.old_header(), new_columns=True)
        self.assertEqual(added.header[-4:], list(g.NEW_COLUMNS))

    def test_dt_quests_has_the_new_columns(self):
        result = run()
        self.assertEqual(result.header, list(g.DEFAULT_HEADER))
        self.assertEqual(messages(result, "error"), [])

    def test_new_columns_already_in_the_header(self):
        folder = self.scratch()
        header = folder / "DT_Quests.csv"
        header.write_text(",".join(g.BASE_HEADER + ("AnyPrerequisiteQuestIDs", "ExclusiveWithQuestIDs", "ObjectiveTimeLimitSeconds")) + "\n")
        result = run(header_from=header)
        rows = rows_of(result)
        self.assertEqual(result.header[-3:], ["AnyPrerequisiteQuestIDs", "ExclusiveWithQuestIDs", "ObjectiveTimeLimitSeconds"])
        self.assertEqual(rows["Quest_T_Answer"]["AnyPrerequisiteQuestIDs"], "(Quest_T_Sworn,Quest_T_Refused)")
        self.assertEqual(rows["Quest_T_Answer"]["ObjectiveTimeLimitSeconds"], "0")
        self.assertEqual(messages(result, "error"), [])

    def test_escort_fallback_is_listed(self):
        result = run(new_columns=True)
        self.assertTrue(any(ids[0] == "Quest_T_EscortAsk" and kinds == ["Escort"] for ids, kinds, _, _ in result.fallbacks))
        self.assertEqual(rows_of(result)["Quest_T_EscortRide"]["ObjectiveType"], "KillEncounter")

    def test_bad_rows_are_dropped_and_reported(self):
        doc = DOC.replace("| KillEncounter | `Encounter_T_Ambush` |", "| EscortNpc | `npc_test_pim` |")
        doc += "| `Quest_T_Arrive` | Again | Again. | — | TalkToNpc | `npc_test_clerk` | 1 | `POI_TestQuay` | — | 10 XP | |\n"
        doc += "| `Quest_T_Short` | Short | Too few cells. |\n"
        result = run(doc, new_columns=True)
        errors = "\n".join(messages(result, "error"))
        self.assertIn("ObjectiveType 'EscortNpc' does not exist", errors)
        self.assertIn("Quest_T_Arrive is already defined", errors)
        self.assertIn("row has 3 cells, the header 11", errors)
        rows = rows_of(result)
        self.assertNotIn("Quest_T_EscortRide", rows)
        self.assertEqual(rows["Quest_T_Arrive"]["DisplayName"], "Arrived")

    def test_csv_round_trip_keeps_commas_and_quotes(self):
        doc = DOC.replace('"Choose."', 'He said "choose", and left.')
        result = run(doc, new_columns=True)
        text = g.to_csv(result)
        self.assertIn('"He said ""choose"", and left."', text)
        self.assertEqual(rows_of(result)["Quest_T_Factions"]["CompletionText"], 'He said "choose", and left.')
        self.assertTrue(text.endswith("\n") and "\r" not in text)

    def test_cli(self):
        folder = self.scratch()
        doc = folder / "continent-99-test.md"
        doc.write_text(DOC, encoding="utf-8")
        out = folder / "Continents" / "Test" / "Quests.csv"
        with contextlib.redirect_stderr(io.StringIO()) as err:
            self.assertEqual(g.main([str(doc), "--out", str(out), "--new-columns"]), 0)
        self.assertIn("continent-99-test.md: 14 rows from 4 tables (2 main, 12 optional)", err.getvalue())
        self.assertIn("choice: Quest_T_SideA, Quest_T_SideB, Quest_T_SideC", err.getvalue())
        self.assertIn("any-of: Quest_T_Answer after any of Quest_T_Sworn, Quest_T_Refused", err.getvalue())
        self.assertIn("fallback: rows Quest_T_EscortAsk .. Quest_T_GiftB", err.getvalue())
        self.assertEqual(len(out.read_text(encoding="utf-8").splitlines()), 15)                        # header + 14 rows
        with contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(g.main([str(doc), "--out", str(out), "--new-columns", "--strict"]), 1)   # a warning
            old = str(self.old_header())
            self.assertEqual(g.main([str(doc), "--out", str(out), "--header-from", old]), 1)          # AnyOf dropped
        self.assertEqual(len(out.read_text(encoding="utf-8").splitlines()), 14)
        with contextlib.redirect_stdout(io.StringIO()) as stdout, contextlib.redirect_stderr(io.StringIO()):
            g.main([str(doc), "--new-columns", "--no-header"])
        self.assertTrue(stdout.getvalue().startswith("Quest_T_Arrive,Quest_T_Arrive,"))
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            g.main([str(folder / "missing.md")])


class GddDocumentTests(unittest.TestCase):
    """The real continent documents convert without dropping a row."""

    def check(self, name):
        path = CONTINENTS / name
        rows = len(re.findall(r"^\| `Quest_", path.read_text(encoding="utf-8"), re.M))
        result = g.convert([path], new_columns=True)
        self.assertEqual(messages(result, "error"), [])
        self.assertEqual(len(result.quests), rows)
        return result

    def test_ashveil(self):
        result = self.check("continent-03-ashveil.md")
        self.assertEqual(len(result.quests), 50)
        self.assertEqual(sum(q.values["bOptional"] == "False" for q in result.quests), 6)
        # The Weighing closes the Voice rows the player never took; the Voices close each other.
        voices = ["Quest_AV_VoiceHalga", "Quest_AV_VoiceTorsk", "Quest_AV_VoiceUlka"]
        self.assertEqual([(closer, closed) for closer, closed, _, _ in result.closings], [("Quest_AV_Weighing", voices)])
        rows = {q.quest_id: q.values for q in result.quests}
        self.assertEqual(rows["Quest_AV_Weighing"]["ClosesQuestIDs"], "(" + ",".join(voices) + ")")
        self.assertEqual(rows["Quest_AV_Weighing"]["ExclusiveWithQuestIDs"], "")
        self.assertEqual(rows["Quest_AV_VoiceHalga"]["ClosesQuestIDs"], "")
        self.assertIn(voices, [ids for ids, _, _ in result.choice_groups])
        self.assertEqual(messages(result, "warning"), [])

    def test_tidemarch(self):
        result = self.check("continent-06-tidemarch.md")
        self.assertEqual(len(result.quests), 50)
        groups = [ids for ids, _, _ in result.choice_groups]
        self.assertIn(["Quest_TM_PageTorn", "Quest_TM_PageKept", "Quest_TM_DebtSold"], groups)
        self.assertIn(["Quest_TM_ForgeriesReported", "Quest_TM_ForgeriesProtected"], groups)

    def test_thistlewind_and_sunwound(self):
        self.check("continent-04-thistlewind.md")
        self.check("continent-07-sunwound.md")


if __name__ == "__main__":
    unittest.main()
