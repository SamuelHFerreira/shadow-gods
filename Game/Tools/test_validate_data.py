"""Unit tests for validate_data.py.

Run from the repository root:  python3 -m unittest discover -s Game/Tools -p "test_validate_data.py"
"""
import contextlib
import csv
import io
import shutil
import tempfile
import unittest
from pathlib import Path

import validate_data as v

REPO = Path(__file__).resolve().parents[2]


def quest(quest_id, **cells):
    """A DT_Quests row: a talk quest with the given cells overriding the defaults."""
    row = {
        "Name": quest_id, "QuestID": quest_id, "DisplayName": "Test", "ObjectiveText": "Do it.", "PrerequisiteQuestIDs": "",
        "ObjectiveType": "TalkToNpc", "ObjectiveTargetID": "npc_eric_herald", "ObjectiveCount": "1",
        "ObjectiveLocationID": "POI_Herald", "RestrictedToClassIDs": "", "bOptional": "True", "RewardExperience": "0",
        "RewardCurrency": "0", "RewardTalentPoints": "0", "RewardItemID": "", "RewardItemCount": "0", "RewardTalentID": "",
        "RewardClassID": "", "CompletionWorldEventID": "", "CompletionText": "", "bEndsVerticalSlice": "False",
        "AnyPrerequisiteQuestIDs": "", "ExclusiveWithQuestIDs": "", "ClosesQuestIDs": "", "ObjectiveTimeLimitSeconds": "0",
    }
    row.update(cells)
    return row


def roster(name, **cells):
    """A DT_Roster row: a storyteller with the given cells overriding the defaults."""
    row = {"Name": name, "QuestNpcID": "npc_ashveil_test", "DisplayName": "Test", "NpcRole": "Storyteller", "SpotID": "Spot_Proving_Warden"}
    row.update(cells)
    return row


def encounter(name, **cells):
    """A DT_Encounters row of Encounter_AV_Test with the given cells overriding the defaults."""
    row = {"Name": name, "EncounterID": "Encounter_AV_Test", "EnemyClass": "/Script/ShadowGods.ShadowGodsEnemy_Undead",
           "SpotID": "Spot_Proving_Field", "Offset": "(X=0.000000,Y=0.000000,Z=0.000000)", "Yaw": "0.000000"}
    row.update(cells)
    return row


def item(item_id, **cells):
    """A DT_Items row: a plain material with the given cells overriding the defaults."""
    row = {"Name": item_id, "ItemID": item_id, "DisplayName": "Test", "ItemType": "Material", "EquipSlot": "None",
           "BaseValue": "10", "RequiredLevel": "1", "UseEffect": "None", "UseDurationSeconds": "0"}
    row.update(cells)
    return row


class ScratchRepo:
    """A copy of the parts of the repository the validator reads, to break on purpose."""

    def __init__(self, test):
        folder = tempfile.TemporaryDirectory()
        test.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        for part in ("Game/Content/Data", "Game/Config"):
            shutil.copytree(REPO / part, self.root / part)
        shutil.copytree(REPO / "Game" / "Source", self.root / "Game" / "Source",
                        ignore=shutil.ignore_patterns("*.png", "*.jpg"))
        (self.root / "GDD").mkdir()
        shutil.copy(REPO / "GDD" / "data-dictionary.md", self.root / "GDD" / "data-dictionary.md")
        self.data = self.root / "Game" / "Content" / "Data"

    def header(self, table):
        with open(self.data / f"{table}.csv", encoding="utf-8", newline="") as handle:
            return next(csv.reader(handle))

    def write_part(self, folder, part, table, rows):
        path = self.data / "Continents" / folder / f"{part}.csv"
        path.parent.mkdir(parents=True, exist_ok=True)
        header = self.header(table)
        with open(path, "w", encoding="utf-8", newline="") as handle:
            writer = csv.writer(handle, lineterminator="\n")
            writer.writerow(header)
            for row in rows:
                writer.writerow([row.get(name, "") for name in header])
        return path

    def clear_parts(self):
        """Every continent folder back to header-only parts (no roster, encounters or SPOTS.md), so a
        test sees only the base tables and the rows it writes, whatever the kingdoms hold today."""
        for folder in (self.data / "Continents").iterdir():
            for path in folder.iterdir():
                if path.name in ("Roster.csv", "Encounters.csv", "SPOTS.md"):
                    path.unlink()
                elif path.suffix == ".csv":
                    table = "DT_Shop_Starting" if path.stem == "Shops" else f"DT_{path.stem}"
                    path.write_text(",".join(self.header(table)) + "\n", encoding="utf-8")

    def write_spots(self, folder, *spots):
        path = self.data / "Continents" / folder / "SPOTS.md"
        path.write_text("| SpotID |\n|---|\n" + "".join(f"| `{spot}` |\n" for spot in spots), encoding="utf-8")

    def edit(self, rel, old, new, count=1):
        path = self.root / rel
        text = path.read_text(encoding="utf-8")
        assert old in text, (rel, old)
        path.write_text(text.replace(old, new, count), encoding="utf-8")

    def add_tags(self, folder, *tags, section=v.TAG_FILE_SECTION, prefix=""):
        path = self.root / "Game" / "Config" / "Tags" / f"{folder}.ini"
        lines = [f"[{section}]"] + [f'{prefix}GameplayTagList=(Tag="{tag}",DevComment="Test.")' for tag in tags]
        path.write_text("\n".join(lines) + "\n", encoding="utf-8")

    def validate(self, fix=False):
        _, report = v.validate(self.root, fix)
        return report


def text(report):
    return "\n".join(report.errors + report.warnings)


class CurrentDataTests(unittest.TestCase):
    def test_current_data_passes(self):
        tables, report = v.validate(REPO)
        self.assertEqual(report.errors, [])
        self.assertIn("DT_Quests", tables)
        self.assertIn("DT_Lanes", tables)
        self.assertEqual(tables["DT_Quests"].part, "Quests")
        self.assertGreater(len(tables["DT_Quests"].rows), 0)

    def test_reads_the_game_s_tables_and_structs(self):
        texts = [v.strip_comments(p.read_text(encoding="utf-8", errors="replace")) for p in v.source_files(REPO)]
        structs = v.find_structs(texts)
        columns = [c.name for c in structs["FST_QuestDefinition"]]
        self.assertEqual(columns[:2], ["QuestID", "DisplayName"])
        self.assertIn("ExclusiveWithQuestIDs", columns)
        self.assertTrue(next(c for c in structs["FST_QuestDefinition"] if c.name == "ClosesQuestIDs").is_array)
        self.assertIn("EscortNpc", v.find_enums(texts)["EShadowGodsQuestObjectiveType"])
        self.assertEqual(v.find_max_level(texts), 20)

    def test_cli(self):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            self.assertEqual(v.main(["--quiet"]), 0)
        self.assertRegex(out.getvalue(), r"\d+ tables, \d+ rows \(\d+ from continent parts\); 0 errors")
        self.assertNotIn("pending:", out.getvalue())


class BrokenDataTests(unittest.TestCase):
    def setUp(self):
        self.repo = ScratchRepo(self)
        self.repo.clear_parts()

    def test_bare_array_cell(self):
        self.repo.edit("Game/Content/Data/DT_Quests.csv", ",(Quest_HeraldSummons),KillEncounter", ",Quest_HeraldSummons,KillEncounter")
        self.assertIn("needs parentheses", text(self.repo.validate()))

    def test_part_rows_merge_and_duplicates_are_errors(self):
        self.repo.add_tags("Ashveil", "Quest_AV_A")
        self.repo.write_part("Ashveil", "Quests", "DT_Quests", [quest("Quest_AV_A"), quest("Quest_HeraldSummons")])
        report = self.repo.validate()
        self.assertTrue(any("duplicate row name Quest_HeraldSummons" in e and "Continents/Ashveil/Quests.csv" in e for e in report.errors))
        self.assertFalse(any("Quest_AV_A" in e for e in report.errors))

    def test_exclusions_are_symmetric(self):
        self.repo.add_tags("Ashveil", "Quest_AV_A", "Quest_AV_B", "Quest_AV_C")
        self.repo.write_part("Ashveil", "Quests", "DT_Quests", [
            quest("Quest_AV_A", ExclusiveWithQuestIDs="(Quest_AV_B)", ObjectiveTargetID="npc_millhaven_trader"),
            quest("Quest_AV_B"),
            quest("Quest_AV_C", ExclusiveWithQuestIDs="(Quest_AV_C)"),
        ])
        errors = text(self.repo.validate())
        self.assertIn("Quest_AV_A is exclusive with Quest_AV_B, but Quest_AV_B does not name Quest_AV_A back", errors)
        self.assertIn("Quest_AV_C names itself as exclusion", errors)

    def test_closes_is_one_way_but_never_on_what_follows(self):
        self.repo.add_tags("Ashveil", "Quest_AV_Voice", "Quest_AV_Weighing", "Quest_AV_After", "Quest_AV_Odd")
        self.repo.write_part("Ashveil", "Quests", "DT_Quests", [
            quest("Quest_AV_Voice"),
            quest("Quest_AV_Weighing", ClosesQuestIDs="(Quest_AV_Voice,Quest_AV_After)"),
            quest("Quest_AV_After", PrerequisiteQuestIDs="(Quest_AV_Weighing)"),
            quest("Quest_AV_Odd", PrerequisiteQuestIDs="(Quest_AV_Voice)", ClosesQuestIDs="(Quest_AV_Voice)"),
        ])
        report = self.repo.validate()
        self.assertFalse(any("Quest_AV_Voice is exclusive" in e for e in report.errors))    # one way: no symmetry asked
        self.assertIn("Quest_AV_After needs Quest_AV_Weighing, and completing Quest_AV_Weighing closes Quest_AV_After", text(report))
        self.assertIn("Quest_AV_Odd closes its own prerequisite Quest_AV_Voice", "\n".join(report.warnings))

    def test_choices_handed_in_to_the_same_npc_warn(self):
        self.repo.add_tags("Sunwound", "Quest_SW_A", "Quest_SW_B", "Quest_SW_Next")
        self.repo.write_part("Sunwound", "Quests", "DT_Quests", [
            quest("Quest_SW_A", ExclusiveWithQuestIDs="(Quest_SW_B)"),
            quest("Quest_SW_B", ExclusiveWithQuestIDs="(Quest_SW_A)"),
            quest("Quest_SW_Next", PrerequisiteQuestIDs="(Quest_SW_A)", bOptional="False"),
        ])
        report = self.repo.validate()
        self.assertEqual(report.errors, [])
        self.assertIn("both handed in to npc_eric_herald", "\n".join(report.warnings))

    def test_unknown_references_fail_and_proposed_ones_are_pending(self):
        self.repo.add_tags("Ashveil", "Quest_AV_Weighed", "Quest_AV_Typo")
        self.repo.write_part("Ashveil", "Quests", "DT_Quests", [
            quest("Quest_AV_Weighed", PrerequisiteQuestIDs="(Quest_WM_LongLanes)", ObjectiveTargetID="npc_ashveil_weighclerk",
                  ObjectiveLocationID="POI_BallastWeighGate"),
            quest("Quest_AV_Typo", ObjectiveLocationID="POI_BalastWeighGate", RewardItemID="Item_Nothing"),
        ])
        report = self.repo.validate()
        errors = "\n".join(report.errors)
        self.assertIn("ObjectiveLocationID POI_BalastWeighGate is not a known location", errors)
        self.assertIn("RewardItemID Item_Nothing is not a known item", errors)
        self.assertNotIn("Quest_AV_Weighed", errors)
        for pending in ("Quest_WM_LongLanes", "npc_ashveil_weighclerk", "POI_BallastWeighGate"):
            self.assertIn(pending, report.pending)
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(v.main(["--root", str(self.repo.root)]), 1)

    def test_quests_and_events_must_be_tags_in_the_read_section(self):
        self.repo.add_tags("Tidemarch", "Quest_TM_A", section="/Script/GameplayTags.GameplayTagsSettings")
        self.repo.write_part("Tidemarch", "Quests", "DT_Quests", [quest("Quest_TM_A", CompletionWorldEventID="Event_TM_Nope")])
        errors = text(self.repo.validate())
        self.assertIn("which the engine does not read here", errors)
        self.assertIn("QuestID Quest_TM_A is not a gameplay tag", errors)
        self.assertIn("CompletionWorldEventID Event_TM_Nope is not a gameplay tag", errors)
        self.repo.add_tags("Tidemarch", "Quest_TM_A", "Event_TM_Nope")
        self.assertEqual(self.repo.validate().errors, [])
        # Read on its own, a tag file takes no '+': UE 5.8 ignores "+GameplayTagList=" there.
        self.repo.add_tags("Tidemarch", "Quest_TM_A", "Event_TM_Nope", prefix="+")
        errors = text(self.repo.validate())
        self.assertIn("write 'GameplayTagList=' without the '+'", errors)
        self.assertIn("QuestID Quest_TM_A is not a gameplay tag", errors)

    def test_headers(self):
        stale = self.repo.data / "Continents" / "Ashveil" / "Items.csv"
        stale.write_text("Name,ItemID\n", encoding="utf-8")
        report = self.repo.validate()
        self.assertEqual(report.errors, [])
        self.assertTrue(any("skeleton part" in w and "Items.csv" in w for w in report.warnings))
        with contextlib.redirect_stderr(io.StringIO()):
            report = self.repo.validate(fix=True)
        self.assertEqual(stale.read_text(encoding="utf-8").splitlines()[0], ",".join(self.repo.header("DT_Items")))
        self.assertFalse(any("skeleton part" in w for w in report.warnings))
        broken = self.repo.write_part("Ashveil", "Quests", "DT_Quests", [quest("Quest_AV_A")])
        broken.write_text(broken.read_text(encoding="utf-8").replace(",ClosesQuestIDs", ",Closes"), encoding="utf-8")
        errors = text(self.repo.validate())
        self.assertIn("missing column(s) ClosesQuestIDs", errors)
        self.assertIn("column(s) Closes not in FST_QuestDefinition", errors)

    def test_reserved_escort_type(self):
        self.repo.add_tags("Ashveil", "Quest_AV_Soup")
        self.repo.write_part("Ashveil", "Quests", "DT_Quests", [quest("Quest_AV_Soup", ObjectiveType="EscortNpc")])
        self.assertIn("reserved until P1-F", text(self.repo.validate()))

    def test_prerequisite_cycle(self):
        self.repo.add_tags("Ashveil", "Quest_AV_X", "Quest_AV_Y")
        self.repo.write_part("Ashveil", "Quests", "DT_Quests", [
            quest("Quest_AV_X", PrerequisiteQuestIDs="(Quest_AV_Y)"), quest("Quest_AV_Y", AnyPrerequisiteQuestIDs="(Quest_AV_X)")])
        self.assertIn("prerequisite cycle", text(self.repo.validate()))

    def test_lanes(self):
        self.repo.edit("Game/Content/Data/DT_Lanes.csv", "Quest_WM_LongLanes,18,1,", "Quest_WM_LongLanes,18,7,")
        self.repo.edit("Game/Content/Data/DT_Lanes.csv", "Lane_TideLane,The Tide Lane,POI_MoonhytheMooringMills,POI_GaleportLanes,the Dutiful",
                       "Lane_TideLane,The Tide Lane,POI_MoonhytheMooringMills,POI_GaleportLanes,")
        errors = text(self.repo.validate())
        self.assertIn("MinVesselRank 7 is not a vessel class rank", errors)
        self.assertIn("a passage lane names its packet", errors)

    def test_continent_folders(self):
        (self.repo.data / "Continents" / "Nowhere").mkdir()
        self.repo.edit("Game/Content/Data/DT_Continents.csv", '"(X=0.000000,Y=28000000.000000,Z=0.000000)"',
                       '"(X=14000000.000000,Y=15000000.000000,Z=0.000000)"')
        errors = text(self.repo.validate())
        self.assertIn("Continents/Nowhere: no DT_Continents row has this DataFolder", errors)
        self.assertIn("panoramas do not overlap", errors)

    def test_code_shop_without_rows(self):
        self.repo.edit("Game/Content/Data/DT_Shop_Starting.csv", ",Shop_Vale_General,", ",Shop_Vale_Generic,", count=-1)
        self.assertIn("Shop_Vale_General, which has no DT_Shop_Starting rows", text(self.repo.validate()))

    def test_roster_and_encounter_parts(self):
        personas = Path("ControlPlane") / "src" / "services" / "db" / "personas"
        shutil.copytree(REPO / personas, self.repo.root / personas)
        self.repo.add_tags("Ashveil", "Quest_AV_Shift", "Quest_AV_Rail", "Event_AV_Known")
        self.repo.write_spots("Ashveil", "Spot_Ballast_Listed")
        self.repo.write_part("Ashveil", "Quests", "DT_Quests", [
            quest("Quest_AV_Shift", ObjectiveType="KillEncounter", ObjectiveTargetID="Encounter_AV_Test", ObjectiveCount="3"),
            quest("Quest_AV_Rail", ObjectiveTargetID="npc_ashveil_test"),
        ])
        self.repo.write_part("Ashveil", "Roster", "DT_Roster", [
            roster("Ballast_Test", SpotID="Spot_Ballast_Listed", RequiredWorldEvents="(Event_AV_Known)"),
            roster("Ballast_Vendor", NpcRole="Vendor", SpotID="Spot_Ballast_Listed"),
            roster("Ballast_Ferry", NpcRole="Ferry", MooringID="POI_BallastMouthPiers", SpotID="Spot_Ballast_Listed"),
            roster("Ballast_Lost", SpotID="Spot_Ballast_Nowhere", BlockedByWorldEvents="(Event_AV_Unknown)",
                   ControlPlaneId="npc_ashveil_nobody"),
        ])
        self.repo.write_part("Ashveil", "Encounters", "DT_Encounters", [
            encounter("AV_Test_1", EnemyClass="/Script/ShadowGods.ShadowGodsEnemy_ClockedZealot"),
            encounter("AV_Test_2", EnemyClass="/Script/ShadowGods.ShadowGodsEnemy_Typo"),
        ])
        report = self.repo.validate()
        errors, warnings = "\n".join(report.errors), "\n".join(report.warnings)
        self.assertIn("Ballast_Vendor: a Vendor needs its ShopID", errors)
        self.assertIn("Ballast_Ferry: a Ferry needs its FerryDestinationID", errors)
        self.assertIn("variant world event Event_AV_Unknown is not a gameplay tag", errors)
        self.assertIn("no class ShadowGodsEnemy_Typo in Source/", errors)
        self.assertIn("Quest_AV_Shift counts 3 of Encounter_AV_Test, which spawns 2", errors)
        self.assertNotIn("Event_AV_Known", errors)
        self.assertNotIn("npc_ashveil_test", errors)                     # the roster part defines it
        self.assertIn("SpotID Spot_Ballast_Nowhere is neither built", warnings)
        self.assertIn("ControlPlaneId npc_ashveil_nobody is no authored persona", warnings)
        self.assertIn("the engine does not merge Roster parts yet", warnings)
        for pending in ("Spot_Ballast_Listed", "ShadowGodsEnemy_ClockedZealot", "POI_BallastMouthPiers"):
            self.assertIn(pending, report.pending)
        self.assertEqual(report.pending["Spot_Ballast_Listed"][0], "spot")
        # Rows that show under different world events: the count can't be checked, so it warns.
        self.repo.write_part("Ashveil", "Encounters", "DT_Encounters", [
            encounter("AV_Test_1"), encounter("AV_Test_2"), encounter("AV_Test_3", RequiredWorldEvents="(Event_AV_Known)")])
        report = self.repo.validate()
        self.assertNotIn("Encounter_AV_Test, which spawns", "\n".join(report.errors))
        self.assertIn("rows show under different world events", "\n".join(report.warnings))

    def test_item_effect_columns(self):
        self.repo.write_part("Tidemarch", "Items", "DT_Items", [
            item("Item_TM_Good", ItemType="Consumable", UseEffect="Buff", UseStats="MaxPoise=20;Defense=-2", UseDurationSeconds="60"),
            item("Item_TM_Typo", EquipSlot="Body", EquipStats="Defence=3"),
            item("Item_TM_Unworn", EquipStats="Defense=3"),
            item("Item_TM_Bare", EquipSlot="Accessory"),
            item("Item_TM_Untimed", ItemType="Consumable", UseEffect="HealOverTime", UseStats="Health=0.3"),
            item("Item_TM_Whole", ItemType="Consumable", UseEffect="Restore", UseStats="Mana=2"),
            item("Item_TM_Armour", ItemType="Armor", UseEffect="Heal"),
        ])
        self.repo.write_part("Tidemarch", "Shops", "DT_Shop_Starting", [
            {"Name": "Shop_TM_Test__Item_TM_Good", "ShopID": "Shop_TM_Test", "ItemID": "Item_TM_Good", "Price": "22",
             "StockCount": "-1", "RequiredWorldEvent": "Event_TM_Nope"}])
        errors = text(self.repo.validate())
        self.assertNotIn("Item_TM_Good", errors.replace("Shop_TM_Test__Item_TM_Good", ""))
        self.assertIn("Item_TM_Typo.EquipStats: 'Defence' is not one of: MaxHealth", errors)
        self.assertIn("Item_TM_Unworn: EquipStats on an item that is never worn", errors)
        self.assertIn("Item_TM_Bare: a wearable needs an EquipEffect or EquipStats", errors)
        self.assertIn("Item_TM_Untimed: a Buff or HealOverTime needs a positive UseDurationSeconds", errors)
        self.assertIn("Item_TM_Whole.UseStats: Restore takes fractions of the maximum", errors)
        self.assertIn("Item_TM_Armour: a UseEffect on an item that is not a Consumable", errors)
        self.assertIn("RequiredWorldEvent Event_TM_Nope is not a gameplay tag", errors)


if __name__ == "__main__":
    unittest.main()
