#!/usr/bin/env python3
"""Convert the quest tables of the GDD's continent documents into DT_Quests.csv rows.

Usage:
  python3 Game/Tools/gdd_to_csv.py <document.md> [<document.md> ...] [--out <file.csv>]
                                   [--new-columns] [--no-header] [--header-from <csv>]
                                   [--main-sections <regex>] [--strict] [--quiet]

Every markdown table whose header starts with "| QuestID |" becomes CSV rows, one per quest, in
document order. The columns are QuestID, DisplayName, ObjectiveText, Prereqs, ObjectiveType, Target,
Count, Location, Restrictions, Rewards and CompletionText (DT_Quests.csv's own names are accepted
too, and an optional bOptional column). The CSV has the exact header of
Game/Content/Data/DT_Quests.csv (or --header-from) and goes to stdout, or to --out (its folder is
created). A report goes to stderr. The data packages keep each continent's part in
Game/Content/Data/Continents/<Name>/Quests.csv.

Cells:
  Prereqs        `A`, (`A`, `B`) or a dash -> PrerequisiteQuestIDs "(A,B)". "`A` or `B`" (with
                 `needs: AnyOf`) -> AnyPrerequisiteQuestIDs; mixing "and" and "or" is an error.
  Restrictions   a dash or (`Class_X`, ...) -> RestrictedToClassIDs "(Class_X)". Notes such as
                 "(`needs: Choice`: excludes `Quest_X`)" or "(`needs: Escort`)" are markers.
  Rewards        "600 XP, 200 g, 1 TP, `Talent_...`, `Event_...`", "`Item_X` x3", "`Class_X`" and
                 "...; sets `Event_X`" -> RewardExperience, RewardCurrency, RewardTalentPoints,
                 RewardItemID and RewardItemCount, RewardTalentID, RewardClassID and
                 CompletionWorldEventID. Anything else in the cell is an error: the row is dropped
                 rather than written with a reward missing.
  Text cells     a CompletionText in double quotes loses them (DT_Quests.csv stores the bare
                 line); markdown emphasis (*x*, **x**) and backticks are removed everywhere.
  bOptional      False under a heading that matches --main-sections (default "main thread|world
                 thread"), True elsewhere, unless the table has a bOptional column.

`needs:` features:
  Choice   Mutually exclusive rows -> ExclusiveWithQuestIDs, always symmetric. Read from a cell
           ("excludes `Quest_X`") or from the notes under a table that say `needs: Choice`: the
           table's quest IDs named there, "the last two rows", or else the table's rows that share
           their prerequisites (their number must match the notes' "three ... rows" or "the other
           two" when given). Groups found in the notes are listed in the report for review; notes
           that fit no single group are a warning.
           One-way closing -> ClosesQuestIDs on one row: notes that say `needs: Choice` and
           "Completing <row> closes <rows>", where <row> is one of the table's rows by QuestID or
           DisplayName ("Completing the Weighing closes the Voice rows ..."), and <rows> are the
           QuestIDs named after "closes", or else the rows whose DisplayName the notes quote
           ("The Weight of a Voice") and that share a word with <rows>. "Completing one closes the
           other two" names no row, so it stays a symmetric choice.
  AnyOf    "`A` or `B`" prerequisites -> AnyPrerequisiteQuestIDs.
  Escort, Timer
           The GDD writes these rows in their fallback form (the ambush as a KillEncounter, the
           crossing as a ReachLocation), so they are converted as written and listed in the
           report, to be switched to EscortNpc and ObjectiveTimeLimitSeconds after P1-F. An
           ObjectiveType that does not exist yet (EscortNpc) is an error.
  AnyPrerequisiteQuestIDs, ExclusiveWithQuestIDs, ClosesQuestIDs and ObjectiveTimeLimitSeconds are
  DT_Quests.csv's columns since P0-B. For an older header (--header-from), --new-columns appends
  them. Without them, Choice rows lose their exclusion or closing (a warning) and AnyOf rows are
  dropped (an error), since with no prerequisite they would be active from the start.

Exit status: 0; 1 when a row was dropped, or with --strict on any warning; 2 for bad arguments.
Standard library only.
"""
import argparse
import csv
import io
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
DT_QUESTS = REPO / "Game" / "Content" / "Data" / "DT_Quests.csv"
# DT_Quests.csv's header before P0-B.
BASE_HEADER = ("Name", "QuestID", "DisplayName", "ObjectiveText", "PrerequisiteQuestIDs", "ObjectiveType",
               "ObjectiveTargetID", "ObjectiveCount", "ObjectiveLocationID", "RestrictedToClassIDs", "bOptional",
               "RewardExperience", "RewardCurrency", "RewardTalentPoints", "RewardItemID", "RewardItemCount",
               "RewardTalentID", "RewardClassID", "CompletionWorldEventID", "CompletionText", "bEndsVerticalSlice")
# The columns P0-B added; --new-columns appends them to a header that lacks them.
NEW_COLUMNS = ("AnyPrerequisiteQuestIDs", "ExclusiveWithQuestIDs", "ClosesQuestIDs", "ObjectiveTimeLimitSeconds")
# DT_Quests.csv's header today; used when --header-from cannot be read.
DEFAULT_HEADER = BASE_HEADER + NEW_COLUMNS
OBJECTIVE_TYPES = ("TalkToNpc", "KillEncounter", "KillEnemyType", "ReachLocation")
TARGET_PREFIX = {"TalkToNpc": "npc_", "KillEncounter": "Encounter_", "KillEnemyType": "Enemy_", "ReachLocation": "POI_"}
DEFAULT_MAIN = r"main thread|world thread"
EMPTY = {"", "—", "–", "-", "--", "none", "n/a"}
HEADER_ALIASES = {
    "QuestID": "QuestID", "DisplayName": "DisplayName", "ObjectiveText": "ObjectiveText",
    "Prereqs": "Prereqs", "Prerequisites": "Prereqs", "PrerequisiteQuestIDs": "Prereqs",
    "ObjectiveType": "ObjectiveType", "Target": "Target", "ObjectiveTargetID": "Target",
    "Count": "Count", "ObjectiveCount": "Count", "Location": "Location", "ObjectiveLocationID": "Location",
    "Restrictions": "Restrictions", "RestrictedToClassIDs": "Restrictions", "Rewards": "Rewards",
    "CompletionText": "CompletionText", "bOptional": "bOptional",
}
REQUIRED = ("QuestID", "DisplayName", "ObjectiveText", "Prereqs", "ObjectiveType", "Target", "Count", "Location",
            "Rewards")
ID = r"[A-Za-z_][A-Za-z0-9_.]*"
TICKED_ID = re.compile(r"`(" + ID + r")`")
NUMBERS = {"one": 1, "two": 2, "three": 3, "four": 4, "five": 5, "six": 6, "seven": 7, "eight": 8}
CLOSING = re.compile(r"\bcompleting\s+(.+?)\s+closes\s+(.+?)(?:\(|[.;]\s|[.;]?$)", re.I)
NEEDS_GROUP = re.compile(r"\(([^()]*needs:[^()]*)\)")
NEEDS_ITEM = re.compile(r"`?needs:\s*([A-Za-z]+)`?(?:\s*:\s*([^;()]*))?")
REWARDS = (
    ("xp", re.compile(r"(\d{1,3}(?:,\d{3})+|\d+)\s*XP\b")),
    ("gold", re.compile(r"(\d{1,3}(?:,\d{3})+|\d+)\s*(?:g|gold)\b")),
    ("tp", re.compile(r"(\d+)\s*TPs?\b")),
    ("item", re.compile(r"`?((?:Item|Vessel)_[A-Za-z0-9_]+)`?(?:\s*[x×]\s*(\d+))?")),
    ("talent", re.compile(r"`?(Talent_[A-Za-z0-9_]+)`?")),
    ("class", re.compile(r"`?(Class_[A-Za-z0-9_]+)`?")),
    ("event", re.compile(r"`?((?:Event_|World\.)[A-Za-z0-9_.]+)`?")),
)
REWARD_FILLER = re.compile(r"(?:\b(?:sets|grants|and)\b|[,;+]|\s)+")


class CellError(ValueError):
    """A cell the converter cannot read; the row is dropped."""


@dataclass
class Issue:
    level: str          # "error" (the row is dropped), "warning" or "info"
    where: str          # "<file>:<line>"
    message: str

    def __str__(self):
        return f"{self.level}: {self.where}: {self.message}"


@dataclass
class Table:
    source: str
    line: int
    heading: str
    main: bool
    quests: list = field(default_factory=list)
    notes: list = field(default_factory=list)       # (line number, text) up to the next heading or table


@dataclass
class Quest:
    quest_id: str
    where: str
    table: Table
    values: dict                                     # DT_Quests column -> text
    prereqs: list
    any_prereqs: list
    needs: list                                      # [(kind, detail)] from the cells
    excludes: list = field(default_factory=list)     # filled by resolve()
    closes: list = field(default_factory=list)       # filled by resolve(): one-way


@dataclass
class Result:
    header: list
    quests: list
    issues: list
    choice_groups: list                              # (quest IDs, how it was found, where)
    fallbacks: list                                  # (quest IDs, needs kinds, where, "row" | "storyline")
    closings: list = field(default_factory=list)     # (closer, [closed quest IDs], how it was found, where)


# ------------------------------------------------------------------------------------- cells

def clean_text(text):
    """A text cell as DT_Quests.csv stores it: no markdown emphasis, no backticks, single spaces."""
    text = re.sub(r"\*\*(.+?)\*\*", r"\1", text)
    text = re.sub(r"(?<![\w*])\*(?=\S)(.+?)(?<=\S)\*(?![\w*])", r"\1", text)
    return re.sub(r"\s+", " ", text.replace("`", "")).strip()


def completion_text(cell):
    text = cell.strip()
    if text in EMPTY:
        return ""
    if len(text) >= 2 and text[0] in "\"“" and text[-1] in "\"”" and not re.search(r"[\"“”]", text[1:-1]):
        text = text[1:-1].strip()
        # One quotation in single marks inside the double ones ("'...'"): drop that pair too, unless a
        # mark inside closes or opens a quotation (narration between two quotations keeps them all).
        inner = text[1:-1]
        if len(text) >= 2 and text[0] in "'‘" and text[-1] in "'’" \
                and not re.search(r"[.,!?;:…]['’](?:\s|$)|(?:^|\s)['‘]\w", inner):
            text = inner
    return clean_text(text)


def take_needs(cell):
    """Split `needs: X` markers off a cell: (rest of the cell, [(kind, detail)])."""
    found = []

    def grab(fragment):
        for match in NEEDS_ITEM.finditer(fragment):
            found.append((match.group(1), (match.group(2) or "").strip()))

    def group(match):
        grab(match.group(1))
        return " "

    rest = NEEDS_GROUP.sub(group, cell)
    if "needs:" in rest:
        grab(rest)
        rest = NEEDS_ITEM.sub(" ", rest)
    return rest.strip(), found


def single_id(cell, what):
    value = cell.strip().strip("`").strip()
    if value in EMPTY:
        return ""
    if not re.fullmatch(ID, value):
        raise CellError(f"{what} is not an ID: {cell!r}")
    return value


def id_list(cell, what):
    """'`A`, `B`', '(`A`)', '`A` or `B`' or a dash -> (IDs, set of joiners "and" / "or")."""
    text = cell.strip()
    if text.startswith("(") and text.endswith(")"):
        text = text[1:-1].strip()
    if text.strip("`").strip() in EMPTY:
        return [], set()
    parts = re.split(r"\s*(,|;|&|/|\band\b|\bor\b)\s*", text)
    ids, joiners = [], set()
    for index, part in enumerate(parts):
        if index % 2:
            joiners.add("or" if part in ("or", "/") else "and")
            continue
        token = part.strip().strip("`").strip()
        if not re.fullmatch(ID, token):
            raise CellError(f"{what}: {part.strip()!r} is not an ID (in {cell!r})")
        ids.append(token)
    return ids, joiners


def parse_rewards(cell):
    """The Rewards cell -> {xp, gold, tp, item, item_count, talent, class, event}."""
    out = {"xp": 0, "gold": 0, "tp": 0, "item": "", "item_count": 0, "talent": "", "class": "", "event": ""}
    rest = cell
    if rest.strip() in EMPTY:
        return out
    for kind, pattern in REWARDS:
        matches = list(pattern.finditer(rest))
        if len(matches) > 1:
            names = ", ".join(m.group(0).strip() for m in matches)
            raise CellError(f"Rewards: more than one {kind} ({names}); DT_Quests has one column for it")
        if not matches:
            continue
        match = matches[0]
        if kind in ("xp", "gold", "tp"):
            out[kind] = int(match.group(1).replace(",", ""))
        elif kind == "item":
            out["item"], out["item_count"] = match.group(1), int(match.group(2) or 1)
        else:
            out[kind] = match.group(1)
        rest = rest[:match.start()] + " " + rest[match.end():]
    leftover = REWARD_FILLER.sub(" ", rest).strip()
    if leftover and leftover not in EMPTY:
        raise CellError(f"Rewards: cannot read {leftover!r} (in {cell!r})")
    return out


def array(ids):
    return "(" + ",".join(ids) + ")" if ids else ""


# ------------------------------------------------------------------------------------ tables

def split_row(line):
    text = line.strip()
    if text.startswith("|"):
        text = text[1:]
    if text.endswith("|") and not text.endswith("\\|"):
        text = text[:-1]
    return [cell.strip().replace("\\|", "|") for cell in re.split(r"(?<!\\)\|", text)]


def is_separator(line):
    cells = split_row(line)
    return line.strip().startswith("|") and all(re.fullmatch(r":?-{3,}:?", c) for c in cells if c)


def read_tables(path, main_pattern, issues):
    """The quest tables of one markdown file, with the notes that follow each."""
    path = Path(path)
    lines = path.read_text(encoding="utf-8").splitlines()
    tables, headings, current, fenced = [], {}, None, False
    index = 0
    while index < len(lines):
        line, number = lines[index], index + 1
        stripped = line.strip()
        if stripped.startswith("```"):
            fenced = not fenced
        heading = None if fenced else re.match(r"^(#{1,6})\s+(.*?)\s*#*\s*$", line)
        if heading:
            level = len(heading.group(1))
            headings = {k: v for k, v in headings.items() if k < level}
            headings[level] = heading.group(2)
            current = None
        elif not fenced and stripped.startswith("|") and split_row(stripped)[0] == "QuestID" \
                and index + 1 < len(lines) and is_separator(lines[index + 1]):
            path_text = " > ".join(headings[k] for k in sorted(headings))
            table = Table(path.name, number, path_text, bool(re.search(main_pattern, path_text, re.I)))
            header = [HEADER_ALIASES.get(name.strip("`* "), name) for name in split_row(stripped)]
            missing = [name for name in REQUIRED if name not in header]
            index += 2
            rows = []
            while index < len(lines) and lines[index].strip().startswith("|"):
                rows.append((index + 1, split_row(lines[index])))
                index += 1
            if missing:
                issues.append(Issue("warning", f"{path.name}:{number}", f"QuestID table skipped: no column {', '.join(missing)}"))
                continue
            for row_number, cells in rows:
                where = f"{path.name}:{row_number}"
                if len(cells) != len(header):
                    issues.append(Issue("error", where, f"row has {len(cells)} cells, the header {len(header)}; row dropped"))
                    continue
                try:
                    table.quests.append(parse_quest(dict(zip(header, cells)), table, where))
                except CellError as error:
                    issues.append(Issue("error", where, f"{error}; row dropped"))
            tables.append(table)
            current = table
            continue
        elif current is not None:
            current.notes.append((number, line))
        index += 1
    return tables


def parse_quest(cells, table, where):
    quest_id = single_id(cells["QuestID"], "QuestID")
    if not re.fullmatch(r"Quest_[A-Za-z0-9_]+", quest_id):
        raise CellError(f"QuestID {cells['QuestID']!r} is not Quest_<Name>")
    needs = []
    prereq_text, found = take_needs(cells["Prereqs"])
    needs += found
    prereqs, joiners = id_list(prereq_text, "Prereqs")
    any_prereqs = []
    if "or" in joiners:
        if "and" in joiners:
            raise CellError(f"Prereqs mixes 'and' and 'or': {cells['Prereqs']!r}")
        prereqs, any_prereqs = [], prereqs
    elif any(kind == "AnyOf" for kind, _ in found):
        prereqs, any_prereqs = [], prereqs
    type_text, found = take_needs(cells["ObjectiveType"])
    needs += found
    objective_type = single_id(type_text, "ObjectiveType")
    if objective_type not in OBJECTIVE_TYPES:
        raise CellError(f"ObjectiveType {objective_type!r} does not exist (one of {', '.join(OBJECTIVE_TYPES)}); "
                        "write the GDD's fallback row with an existing type")
    try:
        count = int(cells["Count"].strip().strip("`"))
    except ValueError:
        raise CellError(f"Count is not a whole number: {cells['Count']!r}") from None
    if count < 1:
        raise CellError(f"Count must be at least 1, got {count}")
    restriction_text, found = take_needs(cells.get("Restrictions", ""))
    needs += found
    classes, _ = id_list(restriction_text, "Restrictions")
    if any(not c.startswith("Class_") for c in classes):
        raise CellError(f"Restrictions must be Class_ IDs: {cells['Restrictions']!r}")
    rewards = parse_rewards(cells["Rewards"])
    optional = not table.main
    if "bOptional" in cells and cells["bOptional"].strip() not in EMPTY:
        flag = cells["bOptional"].strip().strip("`").lower()
        if flag not in ("true", "false"):
            raise CellError(f"bOptional must be True or False: {cells['bOptional']!r}")
        optional = flag == "true"
    values = {
        "Name": quest_id,
        "QuestID": quest_id,
        "DisplayName": clean_text(cells["DisplayName"]),
        "ObjectiveText": clean_text(cells["ObjectiveText"]),
        "PrerequisiteQuestIDs": array(prereqs),
        "ObjectiveType": objective_type,
        "ObjectiveTargetID": single_id(cells["Target"], "Target"),
        "ObjectiveCount": str(count),
        "ObjectiveLocationID": single_id(cells["Location"], "Location"),
        "RestrictedToClassIDs": array(classes),
        "bOptional": "True" if optional else "False",
        "RewardExperience": str(rewards["xp"]),
        "RewardCurrency": str(rewards["gold"]),
        "RewardTalentPoints": str(rewards["tp"]),
        "RewardItemID": rewards["item"],
        "RewardItemCount": str(rewards["item_count"]),
        "RewardTalentID": rewards["talent"],
        "RewardClassID": rewards["class"],
        "CompletionWorldEventID": rewards["event"],
        "CompletionText": completion_text(cells.get("CompletionText", "")),
        "bEndsVerticalSlice": "False",
        "ObjectiveTimeLimitSeconds": "0",
    }
    if not values["DisplayName"] or not values["ObjectiveText"]:
        raise CellError("DisplayName and ObjectiveText may not be empty")
    if not values["ObjectiveTargetID"]:
        raise CellError("Target may not be empty")
    return Quest(quest_id, where, table, values, prereqs, any_prereqs, needs)


# ---------------------------------------------------------------------------- notes and links

def note_windows(table):
    """The prose under a table as (first line, text): one per paragraph or list item."""
    windows, buffer, start = [], [], 0
    for number, line in table.notes:
        text = line.strip()
        boundary = not text or text.startswith(("- ", "* ", "|", "```"))
        if boundary and buffer:
            windows.append((start, " ".join(buffer)))
            buffer = []
        if not text or text.startswith(("|", "```")):
            continue
        if not buffer:
            start = number
        buffer.append(text)
    if buffer:
        windows.append((start, " ".join(buffer)))
    return windows


def _number(word):
    return int(word) if word.isdigit() else NUMBERS[word.lower()]


def sibling_groups(quests):
    """Rows of a table that share their (non-empty) prerequisites, in table order."""
    groups = {}
    for quest in quests:
        key = (tuple(sorted(quest.prereqs)), tuple(sorted(quest.any_prereqs)))
        if key != ((), ()):
            groups.setdefault(key, []).append(quest)
    return [group for group in groups.values() if len(group) > 1]


def _title(text):
    """A display name compared loosely: lower case, no leading article, no quotes or emphasis."""
    text = clean_text(text).strip(" \"'“”‘’.").lower()
    return re.sub(r"^(?:the|a|an)\s+", "", text)


def closings_from_notes(table, quests, issues):
    """One-way closings the notes under a table describe: "Completing <quest> closes <rows> (`needs: Choice`)".

    The closer is one of the table's rows, named by its QuestID or its DisplayName ("the Weighing").
    The rows it closes are the QuestIDs named after "closes", or else the rows whose shared
    DisplayName the notes quote ("The Weight of a Voice") and that share a word with the words
    after "closes" ("the Voice rows"). Returns [(closer, [closed], how, where)] and the note
    windows used, so the symmetric reading leaves them alone.
    """
    found, used = [], set()
    by_title = {}
    for quest in quests:
        by_title.setdefault(_title(quest.values["DisplayName"]), []).append(quest)
    for number, text in note_windows(table):
        if not re.search(r"needs:\s*Choice", text):
            continue
        match = CLOSING.search(text)
        if not match:
            continue
        closer_text, closed_text = match.group(1), match.group(2)
        named = TICKED_ID.findall(closer_text)
        closers = [q for q in table.quests if q.quest_id in named] if named else \
            [q for q in table.quests if _title(q.values["DisplayName"]) == _title(closer_text)]
        if len(closers) != 1:
            continue                                 # "completing one closes the other two": a symmetric choice
        closer, where = closers[0], f"{table.source}:{number}"
        used.add(number)
        named = [q for q in TICKED_ID.findall(closed_text) if q.startswith("Quest_") and q != closer.quest_id]
        if named:
            found.append((closer, named, "named in the notes", where))
            continue
        words = {w.lower() for w in re.findall(r"[A-Za-z]{4,}", closed_text)} - {"rows", "player", "never", "took", "quests", "other", "that"}
        groups = []
        for title in re.findall(r"[\"“]([^\"”]+)[\"”]", text):
            rows = [q for q in by_title.get(_title(title), []) if q is not closer]
            if rows and words & {w.lower() for w in re.findall(r"[A-Za-z]{4,}", title)}:
                groups.append((title, rows))
        if len(groups) == 1:
            title, rows = groups[0]
            found.append((closer, [q.quest_id for q in rows], f"the rows titled \"{title}\"", where))
        else:
            issues.append(Issue("warning", where, f"the notes say completing {closer.quest_id} closes {closed_text.strip()!r}, "
                                f"but {len(groups)} groups of rows fit; set ClosesQuestIDs by hand"))
    return found, used


def choice_groups_from_notes(table, issues, skip=()):
    """Exclusive groups that the notes under a table describe with `needs: Choice`."""
    if any(kind == "Choice" for quest in table.quests for kind, _ in quest.needs):
        return []                                    # the cells already say who excludes whom
    found = []
    words = "|".join(NUMBERS) + r"|\d+"
    for number, text in note_windows(table):
        if not re.search(r"needs:\s*Choice", text) or number in skip:
            continue
        where = f"{table.source}:{number}"
        named = set(TICKED_ID.findall(text))
        rows = [quest for quest in table.quests if quest.quest_id in named]
        if len(rows) >= 2:
            found.append((rows, "named in the notes", where))
            continue
        last = re.search(rf"\blast ({words}) rows\b", text, re.I)
        if last and 2 <= _number(last.group(1)) <= len(table.quests):
            count = _number(last.group(1))
            found.append((table.quests[-count:], f"the last {count} rows, as the notes say", where))
            continue
        size = None
        match = re.search(rf"\b({words})\b[\w\s-]{{0,30}}?\brows\b", text, re.I)
        if match:
            size = _number(match.group(1))
        else:
            match = re.search(rf"\bthe other ({words})\b", text, re.I)
            if match:
                size = _number(match.group(1)) + 1
        fits = [group for group in sibling_groups(table.quests) if size is None or len(group) == size]
        if len(fits) == 1:
            how = "rows with the same prerequisites" + (f", {size} as the notes say" if size else "")
            found.append((fits[0], how, where))
        else:
            snippet = text if len(text) <= 160 else text[:157] + "..."
            section = table.heading.split(" > ")[-1]
            fit = f"{len(fits)} groups of rows fit" if fits else "no group of rows fits"
            issues.append(Issue("warning", where, f"the notes under '{section}' say `needs: Choice`, but {fit}; set "
                                f"ExclusiveWithQuestIDs by hand if it applies: {snippet}"))
    return found


def resolve(tables, known_ids, issues):
    """Cross-row work: duplicate IDs, Choice groups, fallbacks, references to unknown quests."""
    quests, seen = [], {}
    for table in tables:
        kept = []
        for quest in table.quests:
            if quest.quest_id in seen:
                issues.append(Issue("error", quest.where,
                                    f"{quest.quest_id} is already defined at {seen[quest.quest_id]}; row dropped"))
                continue
            seen[quest.quest_id] = quest.where
            kept.append(quest)
        table.quests = kept
        quests += kept
    by_id = {quest.quest_id: quest for quest in quests}
    order = {quest.quest_id: index for index, quest in enumerate(quests)}
    links = {quest.quest_id: set() for quest in quests}
    choice_groups, fallbacks = [], []

    def link(a, b, where):
        if a == b:
            return
        for x, y in ((a, b), (b, a)):
            if x in links:
                links[x].add(y)
        if b not in by_id:
            issues.append(Issue("warning", where, f"{a} excludes {b}, which is not in this input"))

    for quest in quests:
        for kind, detail in quest.needs:
            if kind == "Choice":
                partners = TICKED_ID.findall(detail)
                if not partners:
                    issues.append(Issue("warning", quest.where, f"{quest.quest_id}: `needs: Choice` names no quest to exclude"))
                for partner in partners:
                    link(quest.quest_id, partner, quest.where)
        cell_choice = sorted({quest.quest_id} | {p for k, d in quest.needs if k == "Choice" for p in TICKED_ID.findall(d)},
                             key=lambda q: order.get(q, len(order)))
        if len(cell_choice) > 1 and not any(set(cell_choice) == set(g) for g, _, _ in choice_groups):
            choice_groups.append((cell_choice, "the cells' 'excludes'", quest.where))
    closings = []
    for table in tables:
        found, used = closings_from_notes(table, quests, issues)
        for closer, closed, how, where in found:
            closer.closes = sorted(set(closer.closes) | set(closed), key=lambda q: (order.get(q, len(order)), q))
            closings.append((closer.quest_id, closer.closes, how, where))
            for other in closed:
                if other not in by_id:
                    issues.append(Issue("warning", where, f"{closer.quest_id} closes {other}, which is not in this input"))
        for rows, how, where in choice_groups_from_notes(table, issues, used):
            ids = [quest.quest_id for quest in rows]
            for a in ids:
                for b in ids:
                    link(a, b, where)
            choice_groups.append((ids, how, where))
        late = []
        for number, text in note_windows(table):
            kinds = sorted(set(re.findall(r"needs:\s*(Escort|Timer)\b", text)))
            if kinds and table.quests:
                late.append((kinds, f"{table.source}:{number}"))
        marked = any(kind in ("Escort", "Timer") for quest in table.quests for kind, _ in quest.needs)
        if late and not marked:                      # the notes speak for the storyline; cells are more precise
            kinds = sorted({k for ks, _ in late for k in ks})
            fallbacks.append(([q.quest_id for q in table.quests], kinds, late[0][1], "storyline"))
        for quest in table.quests:
            kinds = sorted({kind for kind, _ in quest.needs if kind in ("Escort", "Timer")})
            if kinds:
                fallbacks.append(([quest.quest_id], kinds, quest.where, "row"))
            other = sorted({kind for kind, _ in quest.needs if kind not in ("Choice", "AnyOf", "Escort", "Timer")})
            if other:
                issues.append(Issue("info", quest.where,
                                    f"{quest.quest_id} also needs {', '.join(other)} (converted as written)"))
    for quest in quests:
        quest.excludes = sorted(links[quest.quest_id], key=lambda q: (order.get(q, len(order)), q))
        unknown = [p for p in quest.prereqs + quest.any_prereqs if p not in by_id and p not in known_ids]
        if unknown:
            issues.append(Issue("info", quest.where, f"{quest.quest_id}: prerequisite {', '.join(unknown)} is neither in "
                                "this input nor in DT_Quests.csv"))
        prefix = TARGET_PREFIX[quest.values["ObjectiveType"]]
        if not quest.values["ObjectiveTargetID"].startswith(prefix):
            issues.append(Issue("warning", quest.where, f"{quest.quest_id}: a {quest.values['ObjectiveType']} target "
                                f"usually starts with {prefix}: {quest.values['ObjectiveTargetID']}"))
        if quest.values["ObjectiveLocationID"] and not quest.values["ObjectiveLocationID"].startswith("POI_"):
            issues.append(Issue("warning", quest.where, f"{quest.quest_id}: ObjectiveLocationID is not a POI_: "
                                f"{quest.values['ObjectiveLocationID']}"))
    return quests, choice_groups, fallbacks, closings


# ----------------------------------------------------------------------------------- output

def read_header(path, issues):
    try:
        with open(path, encoding="utf-8", newline="") as handle:
            header = next(csv.reader(handle))
        return [name.lstrip("﻿") for name in header]
    except (OSError, StopIteration) as error:
        issues.append(Issue("warning", str(path), f"cannot read the header ({error}); using DT_Quests.csv's header of today"))
        return list(DEFAULT_HEADER)


def read_known_ids(path):
    try:
        with open(path, encoding="utf-8", newline="") as handle:
            return {row.get("QuestID", "") for row in csv.DictReader(handle)}
    except OSError:
        return set()


def convert(documents, new_columns=False, header_from=DT_QUESTS, main_pattern=DEFAULT_MAIN):
    """Parse the documents and build the rows: a Result. The CSV text comes from to_csv()."""
    issues, tables = [], []
    for document in documents:
        found = read_tables(document, main_pattern, issues)
        if not found:
            issues.append(Issue("warning", Path(document).name, "no QuestID table"))
        tables += found
    quests, choice_groups, fallbacks, closings = resolve(tables, read_known_ids(header_from), issues)
    header = read_header(header_from, issues)
    if new_columns:
        header += [name for name in NEW_COLUMNS if name not in header]
    unknown = [name for name in header if name not in quests_columns()]
    if unknown:
        issues.append(Issue("warning", str(header_from), f"column(s) {', '.join(unknown)} unknown to gdd_to_csv; left empty"))
    kept = []
    for quest in quests:
        quest.values["ExclusiveWithQuestIDs"] = array(quest.excludes)
        quest.values["ClosesQuestIDs"] = array(quest.closes)
        quest.values["AnyPrerequisiteQuestIDs"] = array(quest.any_prereqs)
        if quest.any_prereqs and "AnyPrerequisiteQuestIDs" not in header:
            issues.append(Issue("error", quest.where, f"{quest.quest_id} needs any one of {', '.join(quest.any_prereqs)}, "
                                "which only AnyPrerequisiteQuestIDs can express (--new-columns); row dropped"))
            continue
        if quest.excludes and "ExclusiveWithQuestIDs" not in header:
            issues.append(Issue("warning", quest.where, f"{quest.quest_id} excludes {', '.join(quest.excludes)}; written "
                                "without ExclusiveWithQuestIDs (--new-columns)"))
        if quest.closes and "ClosesQuestIDs" not in header:
            issues.append(Issue("warning", quest.where, f"{quest.quest_id} closes {', '.join(quest.closes)}; written "
                                "without ClosesQuestIDs (--new-columns)"))
        kept.append(quest)
    return Result(header, kept, issues, choice_groups, fallbacks, closings)


def quests_columns():
    return set(DEFAULT_HEADER)


def to_csv(result, header=True):
    buffer = io.StringIO()
    writer = csv.writer(buffer, lineterminator="\n")
    if header:
        writer.writerow(result.header)
    for quest in result.quests:
        writer.writerow([quest.values.get(name, "") for name in result.header])
    return buffer.getvalue()


def report(result, documents, destination, out=None):
    out = out or sys.stderr
    for document in documents:
        name = Path(document).name
        rows = [q for q in result.quests if q.table.source == name]
        tables = {q.table.line for q in rows}
        main = sum(1 for q in rows if q.values["bOptional"] == "False")
        print(f"{name}: {len(rows)} rows from {len(tables)} tables ({main} main, {len(rows) - main} optional)", file=out)
    for ids, how, where in result.choice_groups:
        print(f"choice: {', '.join(ids)} ({how}; {where})", file=out)
    for closer, closed, how, where in result.closings:
        print(f"closes: {closer} closes {', '.join(closed)} ({how}; {where})", file=out)
    for quest in result.quests:
        if quest.any_prereqs:
            print(f"any-of: {quest.quest_id} after any of {', '.join(quest.any_prereqs)} ({quest.where})", file=out)
    for ids, kinds, where, scope in result.fallbacks:
        what = f"rows {ids[0]} .. {ids[-1]}" if len(ids) > 1 else ids[0]
        print(f"fallback: {what} written as the GDD's fallback for needs {', '.join(kinds)} ({scope}; {where})", file=out)
    for issue in result.issues:
        print(issue, file=out)
    errors = sum(1 for i in result.issues if i.level == "error")
    warnings = sum(1 for i in result.issues if i.level == "warning")
    print(f"{len(result.quests)} rows -> {destination}; {errors} errors (rows dropped), {warnings} warnings", file=out)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("documents", nargs="+", help="GDD markdown files with quest tables")
    parser.add_argument("--out", help="CSV file to write (default: stdout); its folder is created")
    parser.add_argument("--new-columns", action="store_true",
                        help=f"append {', '.join(NEW_COLUMNS)} (the columns P0-B added) when the header lacks them")
    parser.add_argument("--no-header", action="store_true", help="write the rows only")
    parser.add_argument("--header-from", default=str(DT_QUESTS), help="CSV whose first row is the header (default DT_Quests.csv)")
    parser.add_argument("--main-sections", default=DEFAULT_MAIN,
                        help=f"regex: tables under a matching heading are bOptional=False (default {DEFAULT_MAIN!r})")
    parser.add_argument("--strict", action="store_true", help="exit 1 on warnings too")
    parser.add_argument("--quiet", action="store_true", help="print only warnings and errors")
    args = parser.parse_args(argv)
    for document in args.documents:
        if not Path(document).is_file():
            parser.error(f"no such file: {document}")
    try:
        re.compile(args.main_sections)
    except re.error as error:
        parser.error(f"--main-sections: {error}")
    result = convert(args.documents, args.new_columns, Path(args.header_from), args.main_sections)
    text = to_csv(result, header=not args.no_header)
    if args.out:
        out = Path(args.out)
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(text, encoding="utf-8", newline="")
    else:
        sys.stdout.write(text)
    if args.quiet:
        result.issues = [i for i in result.issues if i.level != "info"]
        result.choice_groups, result.fallbacks, result.closings = [], [], []
    report(result, args.documents, args.out or "stdout")
    errors = any(i.level == "error" for i in result.issues)
    warnings = any(i.level == "warning" for i in result.issues)
    return 1 if errors or (args.strict and warnings) else 0


if __name__ == "__main__":
    sys.exit(main())
