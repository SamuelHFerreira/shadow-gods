#!/usr/bin/env python3
"""Check Shadow Gods' gameplay data (the CSVs and the tag files) without a UE build.

Usage:
  python3 Game/Tools/validate_data.py [--root <repo>] [--strict] [--quiet] [--fix-skeletons]

It reads what the game reads: the tables UShadowGodsDataSubsystem loads (found in its
Initialize), Content/Data/<Table>.csv and, for tables with parts, every continent's
Content/Data/Continents/<DataFolder>/<Part>.csv in DT_Continents order; the row structs and enums
in Source/ (for the expected columns and values); Config/DefaultGameplayTags.ini, every
Config/Tags/*.ini and the native tags (UE_DEFINE_GAMEPLAY_TAG); and the IDs the code defines,
found as TEXT("POI_..."), TEXT("npc_..."), TEXT("Encounter_..."), TEXT("Enemy_...") and
TEXT("Shop_...") literals outside the tests.

Checks:
  headers      every column of the row struct and nothing else; a part has its base table's header
               (a skeleton part with no rows and a stale header is a warning: --fix-skeletons)
  rows         unique row names across the base CSV and its parts, the ID column equal to the row
               name, the right number of cells, array cells in parentheses ("(A,B)": a bare value
               imports as an empty array), booleans, numbers and enum values
  references   prerequisites, any-of, exclusions (symmetric) and closes; objective targets and
               locations; items, shops, talents, talent trees, classes, races and unlock
               conditions; continents' data folders and respawn points; lanes' landings, quests
               and key items
  tags         every QuestID, quest world event and QuestComplete / WorldEventComplete target is a
               tag in DefaultGameplayTags.ini, Config/Tags/*.ini (under
               [/Script/GameplayTags.GameplayTagsList], the only section the engine reads there,
               and written "GameplayTagList=" without a '+', which the engine would ignore in a
               file it reads on its own) or the native tags
  choices      a quest that needs one whose completion closes it (it never opens), exclusive
               quests handed in to the same NPC (talking completes the first in table order),
               prerequisite cycles

A reference to an ID the data and code do not define yet but GDD/data-dictionary.md proposes
(a kingdom's points of interest before its site is built, say) is "pending", not an error.

Exit status: 0; 1 on any error, or with --strict on any warning or pending reference; 2 for bad
arguments. Standard library only.
"""
import argparse
import csv
import io
import math
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]

DEFAULT_TAGS_SECTION = "/Script/GameplayTags.GameplayTagsSettings"
TAG_FILE_SECTION = "/Script/GameplayTags.GameplayTagsList"
# The column a table's row names must equal.
ID_COLUMNS = {
    "DT_Races": "RaceID", "DT_Classes": "ClassID", "DT_Talents": "TalentID", "DT_UnlockConditions": "UnlockConditionID",
    "DT_Items": "ItemID", "DT_Continents": "ContinentID", "DT_Lanes": "LaneID", "DT_Quests": "QuestID",
}
# Enum values that exist in code but that no row may use yet.
RESERVED_ENUM_VALUES = {("EShadowGodsQuestObjectiveType", "EscortNpc"): "reserved until P1-F: write the GDD's fallback row"}
# Prefixes of the IDs the code defines as TEXT("...") literals, and what they are.
CODE_ID_PREFIXES = {"POI": "location", "npc": "npc", "Encounter": "encounter", "Enemy": "enemy", "Shop": "shop"}
# Columns of any loaded table that define IDs of a kind (P0-A's roster and encounter parts).
DEFINING_COLUMNS = {"QuestNpcID": "npc", "EncounterID": "encounter"}
OBJECTIVE_TARGETS = {"TalkToNpc": "npc", "KillEncounter": "encounter", "KillEnemyType": "enemy", "ReachLocation": "location",
                     "EscortNpc": "npc"}
VESSEL_RANKS = range(0, 6)          # Petrel 0 .. Albatross 5
NO_RANK_QUALIFIES = 99              # DT_Lanes.MinVesselRank: only the key item opens the lane
MAX_SITE_DISTANCE_CM = 300 * 100000  # plan section 1: no site more than 300 km from the origin
MIN_SITE_SPACING_CM = 160 * 100000   # two 80 km panoramas never overlap
ID = re.compile(r"[A-Za-z_][A-Za-z0-9_.]*")


@dataclass
class Column:
    name: str
    type: str

    @property
    def is_array(self):
        return self.type.startswith("TArray<")

    @property
    def enum(self):
        return self.type if re.fullmatch(r"E[A-Z]\w*", self.type) else None


@dataclass
class Row:
    source: str             # path relative to Content/Data
    line: int
    cells: dict

    @property
    def name(self):
        return self.cells.get("Name", "")

    @property
    def where(self):
        return f"{self.source}:{self.line}"

    def get(self, column):
        return self.cells.get(column, "").strip()

    def ids(self, column):
        return array_ids(self.get(column))


@dataclass
class Table:
    name: str
    struct: str
    part: str               # part file name, or "" when the table has no parts
    columns: list
    header: list = field(default_factory=list)
    rows: list = field(default_factory=list)
    part_rows: int = 0

    def by_name(self):
        out = {}
        for row in self.rows:
            out.setdefault(row.name, row)
        return out


class Report:
    def __init__(self):
        self.errors, self.warnings = [], []
        self.pending = {}   # id -> (kind, [where])

    def error(self, where, message):
        self.errors.append(f"error: {where}: {message}")

    def warning(self, where, message):
        self.warnings.append(f"warning: {where}: {message}")

    def pend(self, kind, ident, where):
        self.pending.setdefault(ident, (kind, []))[1].append(where)


def array_ids(cell):
    cell = cell.strip()
    if not cell:
        return []
    if cell.startswith("(") and cell.endswith(")"):
        cell = cell[1:-1]
    return [part.strip() for part in cell.split(",") if part.strip()]


# ------------------------------------------------------------------------------------ source

def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def source_files(root):
    source = root / "Game" / "Source"
    return sorted(p for p in source.rglob("*") if p.suffix in (".h", ".cpp", ".inl") and p.is_file())


def balanced_end(text, start, open_char, close_char):
    """Index just past the bracket that closes the one at text[start]."""
    depth = 0
    for index in range(start, len(text)):
        if text[index] == open_char:
            depth += 1
        elif text[index] == close_char:
            depth -= 1
            if depth == 0:
                return index + 1
    return len(text)


def find_structs(texts):
    """FST_* row structs -> [Column] in declaration order."""
    structs = {}
    pattern = re.compile(r"struct\s+(?:\w+_API\s+)?(F\w+)\s*:\s*public\s+FTableRowBase\s*\{")
    for text in texts:
        for match in pattern.finditer(text):
            body_start = match.end() - 1
            body = text[body_start:balanced_end(text, body_start, "{", "}")]
            columns, position = [], 0
            while True:
                found = body.find("UPROPERTY(", position)
                if found < 0:
                    break
                after = balanced_end(body, found + len("UPROPERTY"), "(", ")")
                end = body.find(";", after)
                declaration = body[after:end].strip()
                declaration = declaration.split("=")[0].split("{")[0].strip()
                name_match = re.search(r"(\w+)\s*$", declaration)
                if name_match:
                    columns.append(Column(name_match.group(1), declaration[:name_match.start()].strip().replace(" ", "")))
                position = end + 1
            structs[match.group(1)] = columns
    return structs


def find_enums(texts):
    enums = {}
    pattern = re.compile(r"UENUM\s*\([^)]*\)\s*enum\s+class\s+(\w+)\s*(?::\s*\w+)?\s*\{(.*?)\};", re.S)
    for text in texts:
        for match in pattern.finditer(text):
            values = []
            for part in re.sub(r"UMETA\s*\([^)]*\)", "", match.group(2)).split(","):
                value = part.split("=")[0].strip()
                if re.fullmatch(r"\w+", value):
                    values.append(value)
            enums[match.group(1)] = values
    return enums


def find_loaded_tables(data_cpp_text):
    """(table, struct) for each LoadTable call in UShadowGodsDataSubsystem::Initialize, and the parts map."""
    tables = re.findall(r'LoadTable\(\s*this\s*,\s*TEXT\("(\w+)"\)\s*,\s*(\w+)::StaticStruct\(\)', data_cpp_text)
    parts = {}
    block = re.search(r"PartTables\[\]\s*=\s*\{(.*?)\};", data_cpp_text, re.S)
    if block:
        parts = dict(re.findall(r'\{\s*TEXT\("(\w+)"\)\s*,\s*TEXT\("(\w+)"\)\s*\}', block.group(1)))
    return tables, parts


def find_code_ids(root):
    """IDs the code defines (TEXT literals outside the tests) by kind, and the native gameplay tags."""
    ids = {kind: set() for kind in CODE_ID_PREFIXES.values()}
    native_tags = set()
    literal = re.compile(r'TEXT\("((' + "|".join(CODE_ID_PREFIXES) + r')_[A-Za-z0-9_]+)"\)')
    for path in source_files(root):
        text = path.read_text(encoding="utf-8", errors="replace")
        native_tags.update(re.findall(r'UE_DEFINE_GAMEPLAY_TAG\w*\(\s*\w+\s*,\s*"([^"]+)"', text))
        if "Tests" in path.parts:
            continue
        for whole, prefix in literal.findall(text):
            ids[CODE_ID_PREFIXES[prefix]].add(whole)
    return ids, native_tags


def find_max_level(texts):
    for text in texts:
        match = re.search(r"MaxCharacterLevel\s*=\s*(\d+)", text)
        if match:
            return int(match.group(1))
    return None


# -------------------------------------------------------------------------------------- tags

def read_tag_ini(path, section_wanted, report, rel, standalone):
    """Tags declared in one ini: [(tag, where)].

    Tags outside section_wanted are not loaded by the engine. A standalone file (Config/Tags/*.ini)
    is read on its own, outside the config hierarchy, where "+Key=" is not an array command: the key
    is literally "+GameplayTagList" and the line is ignored, so it must be written "GameplayTagList=".
    """
    tags, section = [], None
    for number, line in enumerate(path.read_text(encoding="utf-8-sig").splitlines(), 1):
        text = line.strip()
        if not text or text.startswith((";", "#")):
            continue
        if text.startswith("[") and text.endswith("]"):
            section = text[1:-1]
            continue
        match = re.match(r'([-+.!@*^]?)GameplayTagList\s*=\s*\(.*?\bTag\s*=\s*"([^"]*)"', text)
        if not match:
            continue
        where, command, tag = f"{rel}:{number}", match.group(1), match.group(2)
        if section != section_wanted:
            report.error(where, f"tag {tag} is under [{section}], which the engine does not read here; put it under [{section_wanted}]")
            continue
        if standalone and command:
            report.error(where, f"tag {tag}: a Config/Tags file is read on its own, where '{command}GameplayTagList' is not a "
                                "command and the line is ignored; write 'GameplayTagList=' without the '+'")
            continue
        if not re.fullmatch(r"[A-Za-z0-9_]+(?:\.[A-Za-z0-9_]+)*", tag):
            report.error(where, f"{tag!r} is not a valid tag name")
            continue
        tags.append((tag, where))
    return tags


def load_tags(root, report):
    config = root / "Game" / "Config"
    declared = {}
    default = config / "DefaultGameplayTags.ini"
    sources = [(default, DEFAULT_TAGS_SECTION)] if default.is_file() else []
    tag_dir = config / "Tags"
    tag_files = sorted(tag_dir.rglob("*.ini")) if tag_dir.is_dir() else []
    sources += [(path, TAG_FILE_SECTION) for path in tag_files]
    for path, section in sources:
        rel = path.relative_to(root / "Game").as_posix()
        for tag, where in read_tag_ini(path, section, report, rel, standalone=section == TAG_FILE_SECTION):
            if tag in declared:
                report.warning(where, f"tag {tag} is already declared at {declared[tag]}")
            else:
                declared[tag] = where
    return declared, {path.stem for path in tag_files}


# -------------------------------------------------------------------------------------- data

def read_csv(path, rel, report):
    """(header, [Row]) of one CSV; rows with the wrong number of cells are reported and skipped."""
    text = path.read_text(encoding="utf-8-sig")
    reader = csv.reader(io.StringIO(text, newline=""))
    rows, header = [], None
    for cells in reader:
        if header is None:
            header = [cell.strip() for cell in cells]
            continue
        if not any(cell.strip() for cell in cells):
            continue
        where = f"{rel}:{reader.line_num}"
        if len(cells) != len(header):
            report.error(where, f"{len(cells)} cells, the header has {len(header)}")
            continue
        rows.append(Row(rel, reader.line_num, dict(zip(header, cells))))
    return header or [], rows


def header_problems(table, header, base_header=None):
    expected = ["Name"] + [column.name for column in table.columns]
    problems = []
    if not header or header[0] != "Name":
        problems.append("the first column must be Name")
    duplicates = sorted({name for name in header if header.count(name) > 1})
    if duplicates:
        problems.append(f"duplicate column(s) {', '.join(duplicates)}")
    missing = [name for name in expected if name not in header]
    unknown = [name for name in header if name not in expected]
    if missing:
        problems.append(f"missing column(s) {', '.join(missing)}")
    if unknown:
        problems.append(f"column(s) {', '.join(unknown)} not in {table.struct}")
    if base_header is not None and not problems and header != base_header:
        problems.append(f"columns in another order than {table.name}.csv's")
    return problems


def load_tables(root, report, fix_skeletons=False):
    game = root / "Game"
    data = game / "Content" / "Data"
    source_texts = [strip_comments(p.read_text(encoding="utf-8", errors="replace")) for p in source_files(root)]
    structs, enums = find_structs(source_texts), find_enums(source_texts)
    data_cpp = game / "Source" / "ShadowGods" / "Private" / "Data" / "ShadowGodsDataSubsystem.cpp"
    loaded, parts = find_loaded_tables(data_cpp.read_text(encoding="utf-8")) if data_cpp.is_file() else ([], {})
    if not loaded:
        report.error(data_cpp.as_posix(), "found no LoadTable calls: cannot tell which tables the game loads")
    tables = {}
    for name, struct in loaded:
        if struct not in structs:
            report.error(f"{name}.csv", f"row struct {struct} not found in Source/")
            continue
        table = Table(name, struct, parts.get(name, ""), structs[struct])
        path = data / f"{name}.csv"
        if not path.is_file():
            report.error(f"{name}.csv", "missing: the game loads it")
            continue
        table.header, table.rows = read_csv(path, f"{name}.csv", report)
        for problem in header_problems(table, table.header):
            report.error(f"{name}.csv:1", problem)
        tables[name] = table

    folders = []
    continents = tables.get("DT_Continents")
    if continents:
        for row in continents.rows:
            if row.get("DataFolder"):
                folders.append((row.get("DataFolder"), row))
    for table in tables.values():
        if not table.part:
            continue
        for folder, _ in folders:
            path = data / "Continents" / folder / f"{table.part}.csv"
            rel = f"Continents/{folder}/{table.part}.csv"
            if not path.is_file():
                report.warning(rel, f"missing: copy {table.name}.csv's header to start the part")
                continue
            header, rows = read_csv(path, rel, report)
            problems = header_problems(table, header, table.header)
            if problems and rows:
                for problem in problems:
                    report.error(f"{rel}:1", problem)
            elif problems and fix_skeletons:
                path.write_text(",".join(table.header) + "\n", encoding="utf-8", newline="")
                print(f"fixed: {rel}: header copied from {table.name}.csv", file=sys.stderr)
            elif problems:
                report.warning(f"{rel}:1", f"skeleton part (no rows yet): {'; '.join(problems)}; "
                                           f"--fix-skeletons copies {table.name}.csv's header")
            table.rows += rows
            table.part_rows += len(rows)
    return tables, enums, folders


def check_rows(tables, enums, report):
    for table in tables.values():
        seen = {}
        id_column = ID_COLUMNS.get(table.name)
        columns = {column.name: column for column in table.columns}
        for row in table.rows:
            if not row.name:
                report.error(row.where, "no row name")
                continue
            if row.name in seen:
                report.error(row.where, f"duplicate row name {row.name} (first at {seen[row.name]})")
            else:
                seen[row.name] = row.where
            if id_column and row.get(id_column) != row.name:
                report.error(row.where, f"{id_column} {row.get(id_column)!r} differs from the row name {row.name}")
            for name, value in row.cells.items():
                column = columns.get(name)
                if column:
                    check_cell(table, row, column, value.strip(), enums, report)


def check_cell(table, row, column, value, enums, report):
    where, label = row.where, f"{row.name}.{column.name}"
    if column.is_array:
        if value and not (value.startswith("(") and value.endswith(")")):
            report.error(where, f"{label} {value!r}: an array cell needs parentheses, e.g. ({value}); a bare value imports as an empty array")
        return
    if column.type == "bool":
        if value.lower() not in ("true", "false", "1", "0", "yes", "no"):
            report.error(where, f"{label} {value!r} is not True or False")
    elif column.type in ("int32", "int64", "uint8", "int"):
        if not re.fullmatch(r"-?\d+", value):
            report.error(where, f"{label} {value!r} is not a whole number")
    elif column.type in ("float", "double"):
        if not re.fullmatch(r"-?(\d+\.?\d*|\.\d+)(e-?\d+)?f?", value, re.I):
            report.error(where, f"{label} {value!r} is not a number")
    elif column.type in ("FVector", "FVector2D"):
        axes = "XYZ" if column.type == "FVector" else "XY"
        number = r"-?\d+(?:\.\d*)?"
        if not re.fullmatch(r"\(" + ",".join(f"{axis}={number}" for axis in axes) + r"\)", value.replace(" ", "")):
            report.error(where, f"{label} {value!r} is not ({','.join(f'{axis}=...' for axis in axes)})")
    elif column.enum:
        values = enums.get(column.enum)
        if values is not None and value not in values:
            report.error(where, f"{label} {value!r} is not a {column.enum} ({', '.join(values)})")
        elif (column.enum, value) in RESERVED_ENUM_VALUES:
            report.error(where, f"{label} {value}: {RESERVED_ENUM_VALUES[(column.enum, value)]}")
    elif column.type.startswith(("TSubclassOf<", "TSoftObjectPtr<", "TSoftClassPtr<")):
        if value and not value.startswith(("/Script/", "/Game/", "/ShadowGodsArt/")):
            report.error(where, f"{label} {value!r} is not an object path (/Script/... or /Game/...)")


# -------------------------------------------------------------------------------- references

class Resolver:
    def __init__(self, report, defined, proposed):
        self.report, self.defined, self.proposed = report, defined, proposed

    def check(self, kind, ident, where, what):
        if not ident or ident in self.defined.get(kind, ()):
            return True
        if ident in self.proposed:
            self.report.pend(kind, ident, where)
            return True
        self.report.error(where, f"{what} {ident} is not a known {kind}")
        return False


def check_references(tables, folders, root, report, max_level):
    rows = {name: table.by_name() for name, table in tables.items()}
    code_ids, native_tags = find_code_ids(root)
    declared_tags, tag_files = load_tags(root, report)
    tags = set(declared_tags) | native_tags
    dictionary = root / "GDD" / "data-dictionary.md"
    proposed = set(re.findall(r"`([A-Za-z][A-Za-z0-9_.]*)`", dictionary.read_text(encoding="utf-8"))) if dictionary.is_file() else set()

    def names(table):
        return set(rows.get(table, {}))

    def column_values(table, column):
        return {row.get(column) for row in tables[table].rows if row.get(column)} if table in tables else set()

    defined = {
        "quest": names("DT_Quests"), "item": names("DT_Items"), "talent": names("DT_Talents"), "class": names("DT_Classes"),
        "race": names("DT_Races"), "unlock condition": names("DT_UnlockConditions"),
        "talent tree": column_values("DT_Talents", "TalentTreeID"), "shop": column_values("DT_Shop_Starting", "ShopID"),
    }
    for kind in CODE_ID_PREFIXES.values():
        if kind != "shop":                      # the code uses shops; their rows define them
            defined.setdefault(kind, set()).update(code_ids[kind])
    for table in tables.values():
        for column, kind in DEFINING_COLUMNS.items():
            if any(c.name == column for c in table.columns):
                defined[kind].update(row.get(column) for row in table.rows if row.get(column))
    resolve = Resolver(report, defined, proposed)

    def need_tag(tag, where, what):
        if tag and tag not in tags:
            report.error(where, f"{what} {tag} is not a gameplay tag: add it to Config/Tags/<Continent>.ini "
                                "(or Config/DefaultGameplayTags.ini for Valcrest)")

    def rows_of(table):
        return tables[table].rows if table in tables else []

    for row in rows_of("DT_Races"):
        for talent in row.ids("InnateTalentIDs"):
            resolve.check("talent", talent, row.where, "innate talent")
    for row in rows_of("DT_Classes"):
        for talent in row.ids("StartingTalentIDs"):
            resolve.check("talent", talent, row.where, "starting talent")
        for tree in row.ids("AvailableTalentTreeIDs"):
            resolve.check("talent tree", tree, row.where, "talent tree")
        for item in row.ids("StartingItemIDs"):
            resolve.check("item", item, row.where, "starting item")
        resolve.check("class", row.get("PromotedFromClassID"), row.where, "PromotedFromClassID")
    for row in rows_of("DT_Talents"):
        for talent in row.ids("PrerequisiteTalentIDs"):
            resolve.check("talent", talent, row.where, "prerequisite talent")
        resolve.check("unlock condition", row.get("UnlockConditionID"), row.where, "UnlockConditionID")
    for row in rows_of("DT_UnlockConditions"):
        kind, target = row.get("Type"), row.get("TargetID")
        if kind == "QuestComplete":
            resolve.check("quest", target, row.where, "TargetID")
            need_tag(target, row.where, "TargetID")
        elif kind == "WorldEventComplete":
            need_tag(target, row.where, "TargetID")
        elif kind == "LevelReached" and max_level and not 1 <= int(row.get("RequiredLevel") or 0) <= max_level:
            report.error(row.where, f"RequiredLevel {row.get('RequiredLevel')} is outside 1..{max_level}")
    for row in rows_of("DT_Items"):
        for class_id in row.ids("RestrictedToClassIDs"):
            resolve.check("class", class_id, row.where, "restricted class")
        for race in row.ids("RestrictedToRaceIDs"):
            resolve.check("race", race, row.where, "restricted race")
    for row in rows_of("DT_Shop_Starting"):
        resolve.check("item", row.get("ItemID"), row.where, "ItemID")
        if re.fullmatch(r"-?\d+", row.get("Price")) and int(row.get("Price")) <= 0:
            report.error(row.where, f"Price {row.get('Price')} must be positive")
        if row.name != f"{row.get('ShopID')}__{row.get('ItemID')}":
            report.warning(row.where, f"row name {row.name} does not follow <ShopID>__<ItemID>")
    for shop in sorted(code_ids["shop"] - defined["shop"]):
        report.error("Source/", f"the code sells from {shop}, which has no DT_Shop_Starting rows")

    check_quests(tables, rows, resolve, need_tag, report)
    check_continents(tables, folders, root, tag_files, resolve, report)
    check_lanes(tables, resolve, report)


def check_quests(tables, rows, resolve, need_tag, report):
    quests = tables.get("DT_Quests")
    if not quests:
        return
    by_name = rows["DT_Quests"]
    endings = 0
    for row in quests.rows:
        quest, where = row.name, row.where
        need_tag(quest, where, "QuestID")
        need_tag(row.get("CompletionWorldEventID"), where, "CompletionWorldEventID")
        prereqs, any_of = row.ids("PrerequisiteQuestIDs"), row.ids("AnyPrerequisiteQuestIDs")
        exclusive, closes = row.ids("ExclusiveWithQuestIDs"), row.ids("ClosesQuestIDs")
        for column, ids in (("prerequisite", prereqs), ("any-of prerequisite", any_of), ("exclusion", exclusive), ("ClosesQuestIDs", closes)):
            for other in ids:
                if other == quest:
                    report.error(where, f"{quest} names itself as {column}")
                else:
                    resolve.check("quest", other, where, column)
        for other in exclusive:
            partner = by_name.get(other)
            if partner and quest not in partner.ids("ExclusiveWithQuestIDs"):
                report.error(where, f"{quest} is exclusive with {other}, but {other} does not name {quest} back "
                                    f"({partner.where}): exclusions are symmetric")
        for other in prereqs:
            partner = by_name.get(other)
            if other in exclusive or (partner and quest in partner.ids("ClosesQuestIDs")):
                report.error(where, f"{quest} needs {other}, and completing {other} closes {quest}: it can never open")
        for other in sorted(set(prereqs) & set(closes)):
            report.warning(where, f"{quest} closes its own prerequisite {other}, which is complete by then: nothing happens")
        objective, target = row.get("ObjectiveType"), row.get("ObjectiveTargetID")
        kind = OBJECTIVE_TARGETS.get(objective)
        if kind:
            resolve.check(kind, target, where, f"{objective} target")
        resolve.check("location", row.get("ObjectiveLocationID"), where, "ObjectiveLocationID")
        for class_id in row.ids("RestrictedToClassIDs"):
            resolve.check("class", class_id, where, "restricted class")
        resolve.check("item", row.get("RewardItemID"), where, "RewardItemID")
        resolve.check("talent", row.get("RewardTalentID"), where, "RewardTalentID")
        resolve.check("class", row.get("RewardClassID"), where, "RewardClassID")
        if re.fullmatch(r"-?\d+", row.get("ObjectiveCount")) and int(row.get("ObjectiveCount")) < 1:
            report.error(where, "ObjectiveCount must be at least 1")
        limit = row.get("ObjectiveTimeLimitSeconds")
        if limit and re.fullmatch(r"-?\d+(\.\d*)?", limit) and float(limit) != 0:
            report.warning(where, f"ObjectiveTimeLimitSeconds {limit} is not enforced until P1-F")
        endings += row.get("bEndsVerticalSlice").lower() in ("true", "1", "yes")
    if endings != 1:
        report.error("DT_Quests.csv", f"{endings} quests end the vertical slice; exactly one must")

    # Exclusive quests handed in to the same person: talking completes the first and closes the rest.
    for row in quests.rows:
        if row.get("ObjectiveType") != "TalkToNpc":
            continue
        for other in row.ids("ExclusiveWithQuestIDs"):
            partner = by_name.get(other)
            if partner and partner.get("ObjectiveType") == "TalkToNpc" and partner.get("ObjectiveTargetID") == row.get("ObjectiveTargetID") \
                    and row.name < other:
                report.warning(row.where, f"exclusive quests {row.name} and {other} are both handed in to "
                                          f"{row.get('ObjectiveTargetID')}: talking completes the first in table order, so "
                                          "the player cannot choose (give each option its own NPC or fixture)")

    # Prerequisite cycles never open.
    graph = {row.name: row.ids("PrerequisiteQuestIDs") + row.ids("AnyPrerequisiteQuestIDs") for row in quests.rows}
    state, reported = {}, set()

    def visit(node, path):
        state[node] = 1
        for nxt in graph.get(node, ()):
            if state.get(nxt) == 1:
                cycle = path[path.index(nxt):] + [nxt]
                key = frozenset(cycle)
                if key not in reported:
                    reported.add(key)
                    report.error(by_name[node].where, f"prerequisite cycle {' -> '.join(cycle)}: these quests never open")
            elif nxt in graph and not state.get(nxt):
                visit(nxt, path + [nxt])
        state[node] = 2

    for node in graph:
        if not state.get(node):
            visit(node, [node])


def check_continents(tables, folders, root, tag_files, resolve, report):
    continents = tables.get("DT_Continents")
    if not continents:
        return
    data = root / "Game" / "Content" / "Data" / "Continents"
    seen = {}
    for folder, row in folders:
        if folder in seen:
            report.error(row.where, f"DataFolder {folder} is also {seen[folder]}'s")
        seen[folder] = row.name
        if not (data / folder).is_dir():
            report.error(row.where, f"DataFolder {folder}: no folder Content/Data/Continents/{folder}")
        if folder not in tag_files:
            report.warning(row.where, f"DataFolder {folder}: no Config/Tags/{folder}.ini for its tags")
    if data.is_dir():
        for path in sorted(p for p in data.iterdir() if p.is_dir()):
            if path.name not in seen:
                report.error(f"Continents/{path.name}", "no DT_Continents row has this DataFolder: its parts are never loaded")
    sites = []
    for row in continents.rows:
        resolve.check("location", row.get("DefaultRespawnID"), row.where, "DefaultRespawnID")
        match = re.fullmatch(r"\(X=(-?[\d.]+),Y=(-?[\d.]+),Z=(-?[\d.]+)\)", row.get("SiteOrigin").replace(" ", ""))
        if match and row.get("DataFolder"):
            x, y = float(match.group(1)), float(match.group(2))
            if math.hypot(x, y) > MAX_SITE_DISTANCE_CM + 1:
                report.error(row.where, f"SiteOrigin is {math.hypot(x, y) / 100000:.0f} km out; sites stay within 300 km")
            sites.append((row, x, y))
    for index, (row, x, y) in enumerate(sites):
        for other, ox, oy in sites[index + 1:]:
            distance = math.hypot(x - ox, y - oy)
            if distance < MIN_SITE_SPACING_CM:
                report.error(row.where, f"SiteOrigin is {distance / 100000:.0f} km from {other.name}'s; sites need "
                                        f"{MIN_SITE_SPACING_CM // 100000} km so their panoramas do not overlap")


def check_lanes(tables, resolve, report):
    lanes = tables.get("DT_Lanes")
    if not lanes:
        return
    for row in lanes.rows:
        where = row.where
        source, destination = row.get("FromLandingID"), row.get("ToLandingID")
        if not source or not destination:
            report.error(where, "a lane needs FromLandingID and ToLandingID")
        elif source == destination:
            report.error(where, "FromLandingID and ToLandingID are the same landing")
        for landing in (source, destination):
            resolve.check("location", landing, where, "landing")
        resolve.check("quest", row.get("OpenedByQuestID"), where, "OpenedByQuestID")
        resolve.check("item", row.get("KeyItemID"), where, "KeyItemID")
        rank = row.get("MinVesselRank")
        if re.fullmatch(r"-?\d+", rank):
            if int(rank) not in VESSEL_RANKS and int(rank) != NO_RANK_QUALIFIES:
                report.error(where, f"MinVesselRank {rank} is not a vessel class rank (0-5) or {NO_RANK_QUALIFIES} (no rank qualifies)")
            if int(rank) == NO_RANK_QUALIFIES and not row.get("KeyItemID") and row.get("bPassage").lower() != "true":
                report.error(where, "no ship qualifies by rank, there is no key item and no passage: nothing can fly this lane")
        hours = row.get("VoyageHours")
        if re.fullmatch(r"[\d.]+", hours) and float(hours) <= 0:
            report.error(where, "VoyageHours must be positive")
        passage = row.get("bPassage").lower() == "true"
        if passage != bool(row.get("PacketName")):
            report.error(where, "a passage lane names its packet (PacketName), and only a passage lane does")
        if passage and not row.get("OpenedByQuestID"):
            report.error(where, "a passage needs the quest that opens it (OpenedByQuestID)")


# -------------------------------------------------------------------------------------- main

def validate(root, fix_skeletons=False):
    report = Report()
    tables, enums, folders = load_tables(root, report, fix_skeletons)
    check_rows(tables, enums, report)
    source_texts = [p.read_text(encoding="utf-8", errors="replace") for p in source_files(root)]
    check_references(tables, folders, root, report, find_max_level(source_texts))
    return tables, report


def print_report(tables, report, quiet=False, out=None):
    out = out or sys.stdout
    for line in report.errors + report.warnings:
        print(line, file=out)
    if not quiet:
        for ident in sorted(report.pending):
            kind, wheres = report.pending[ident]
            shown = ", ".join(wheres[:3]) + (f" and {len(wheres) - 3} more" if len(wheres) > 3 else "")
            print(f"pending: {ident} ({kind}, proposed in GDD/data-dictionary.md, not built yet): {shown}", file=out)
    rows = sum(len(t.rows) for t in tables.values())
    part_rows = sum(t.part_rows for t in tables.values())
    print(f"{len(tables)} tables, {rows} rows ({part_rows} from continent parts); {len(report.errors)} errors, "
          f"{len(report.warnings)} warnings, {len(report.pending)} pending references", file=out)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--root", default=str(REPO), help="repository root (default: this script's repository)")
    parser.add_argument("--strict", action="store_true", help="exit 1 on warnings and pending references too")
    parser.add_argument("--quiet", action="store_true", help="count pending references instead of listing them")
    parser.add_argument("--fix-skeletons", action="store_true",
                        help="rewrite the header of every part that has no rows yet to its base table's header")
    args = parser.parse_args(argv)
    root = Path(args.root)
    if not (root / "Game" / "Content" / "Data").is_dir():
        parser.error(f"{root} has no Game/Content/Data")
    tables, report = validate(root, args.fix_skeletons)
    print_report(tables, report, args.quiet)
    failed = report.errors or (args.strict and (report.warnings or report.pending))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
