#!/usr/bin/env python3
"""Reviewed fixes on top of gdd_to_csv.py's output for the Thistlewind and Sunwound quest parts.

Idempotent: run it after every regeneration of the two Quests.csv parts with gdd_to_csv.py.
"""
import csv
import io
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
PARTS = REPO / "Game" / "Content" / "Data" / "Continents"

# World events the roster and encounter variants need (the GDD gives these quests none).
EVENTS = {
    "Thistlewind": {
        "Quest_TW_SilentDuel": "Event_TW_DuelAccepted",          # Ithane leaves her post and waits as a foe
        "Quest_TW_SilentDuelFight": "Event_TW_IthaneYielded",    # the foe goes, Ithane stands unmasked
        "Quest_TW_NightChoirSleep": "Event_TW_ChoirDreamEntered",  # the dream's Dreamwracks appear
    },
    "Sunwound": {
        "Quest_SW_Refusal": "Event_SW_RefusalRecorded",          # the King comes up for the King's Bite
        "Quest_SW_UnkeptScout": "Event_SW_UnkeptCampFound",      # hunters at the camp, Joss in the hills
        "Quest_SW_ImraChallenge": "Event_SW_ImraChallenged",     # Imra waits in the Ring of Glass
        "Quest_SW_ImraDuel": "Event_SW_ImraYielded",             # and leaves it once she has yielded
    },
}

# One-way closings the GDD implies but does not write.
CLOSES = {
    "Sunwound": {
        # Betrayed, the Unkept camp is empty: nothing is left to scout.
        "Quest_SW_UnkeptBetrayed": "(Quest_SW_UnkeptScout)",
    },
}

# The GDD's table cell carries an authoring note and the Event_TM_DebtSold variant. The base text
# is the GDD's "none of these yet" variant; the three Tidemarch variants wait for P1-V's
# QuestTextVariants.csv.
TEXTS = {
    "Sunwound": {
        "Quest_SW_EmbassyWitness": ("The Steward will not open the tube until Moonhythe has decided. Hollen goes back "
                                    "to his desk and his square, unsquared."),
    },
}

TEXT_COLUMNS = ("DisplayName", "ObjectiveText", "CompletionText")


def fix(folder):
    path = PARTS / folder / "Quests.csv"
    text = path.read_text(encoding="utf-8")
    reader = csv.reader(io.StringIO(text, newline=""))
    header = next(reader)
    rows = [dict(zip(header, cells)) for cells in reader if any(cell.strip() for cell in cells)]
    by_name = {row["Name"]: row for row in rows}
    for table, column in ((EVENTS, "CompletionWorldEventID"), (CLOSES, "ClosesQuestIDs"), (TEXTS, "CompletionText")):
        for quest, value in table.get(folder, {}).items():
            if quest not in by_name:
                sys.exit(f"{folder}: no row {quest}")
            current = by_name[quest][column]
            if current and current != value and table is not TEXTS:
                sys.exit(f"{folder}: {quest}.{column} is already {current!r}")
            by_name[quest][column] = value
    # Speech inside narration: single quotes, so no cell carries a double quote into the engine's text import.
    for row in rows:
        for column in TEXT_COLUMNS:
            row[column] = row[column].replace('"', "'")
    out = io.StringIO()
    writer = csv.writer(out, lineterminator="\n")
    writer.writerow(header)
    for row in rows:
        writer.writerow([row[column] for column in header])
    path.write_text(out.getvalue(), encoding="utf-8", newline="")
    print(f"{path.relative_to(REPO)}: {len(rows)} rows")


if __name__ == "__main__":
    for folder in ("Thistlewind", "Sunwound"):
        fix(folder)
