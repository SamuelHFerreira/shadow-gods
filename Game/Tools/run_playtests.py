"""Runs headless autoplay playtests of the Shadow Gods vertical slice and summarises them.

Each run starts the game with the autoplay bot (UShadowGodsAutoPlayComponent), which plays through
the same inputs a human uses and writes a JSON report to <project>/Saved/AutoPlay/. Runs use a
fixed 30 fps timestep (-benchmark), so a 10-minute playthrough simulates in well under a minute.

Usage (Windows, from the Game/ folder):
  python Tools/run_playtests.py --engine "C:/Program Files/Epic Games/UE_5.8"
  python Tools/run_playtests.py --engine J:/EpicGames/UE_5.8 --difficulty easy --profile novice average --class Class_Warrior Class_Cleric --seeds 1 2 3 4 5

Profiles model players, not bots: novice / average / skilled differ in reaction time, how often
they read a telegraph at all, timing errors, greed and healing discipline (see
FShadowGodsBotProfile::FromName).

Exit code is 0 when every run finished the slice, 1 otherwise.
"""
import argparse
import concurrent.futures
import json
import pathlib
import subprocess
import sys


def parse_args():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--engine", required=True, help="Unreal Engine 5.8 install root (contains Engine/Binaries)")
    parser.add_argument("--project", default=str(pathlib.Path(__file__).resolve().parent.parent / "ShadowGods.uproject"))
    parser.add_argument("--difficulty", nargs="+", default=["easy"], choices=["easy", "normal", "hard"])
    parser.add_argument("--profile", nargs="+", default=["novice", "average", "skilled"], choices=["masher", "novice", "average", "skilled"])
    parser.add_argument("--class", dest="classes", nargs="+", default=["Class_Warrior"],
                        choices=["Class_Warrior", "Class_Cleric", "Class_Sorcerer", "Class_Rogue"])
    parser.add_argument("--race", default="Race_Human")
    parser.add_argument("--seeds", nargs="+", type=int, default=[1, 2, 3])
    parser.add_argument("--parallel", type=int, default=4, help="games to run at once")
    parser.add_argument("--time-limit", type=int, default=2400, help="game seconds before a run counts as a timeout")
    parser.add_argument("--tag", default="playtest", help="report name prefix")
    parser.add_argument("--summarize-only", action="store_true",
                        help="don't run anything; summarise existing Saved/AutoPlay/<tag>_*.json reports")
    parser.add_argument("--markdown", help="also write the summary table to this Markdown file")
    return parser.parse_args()


def run_one(args, difficulty, profile, class_id, seed):
    name = f"{args.tag}_{difficulty}_{profile}_{class_id.replace('Class_', '')}_{seed}"
    editor = pathlib.Path(args.engine) / "Engine" / "Binaries" / "Win64" / "UnrealEditor-Cmd.exe"
    command = [
        str(editor), args.project, "/Game/Maps/Continent_01/Continent_01_P",
        "-game", "-nullrhi", "-nosound", "-unattended", "-nosplash", "-nop4",
        "-benchmark", "-fps=30", f"-log={name}.log",
        f"-difficulty={difficulty}", f"-autoplay={profile}", f"-seed={seed}",
        f"-class={class_id}", f"-race={args.race}",
        f"-AutoPlayReport={name}", f"-AutoPlayTimeLimit={args.time_limit}",
    ]
    subprocess.run(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=args.time_limit + 600, check=False)
    report = pathlib.Path(args.project).parent / "Saved" / "AutoPlay" / f"{name}.json"
    if not report.exists():
        return {"result": "no_report", "difficulty": difficulty, "profile": profile, "class": class_id, "seed": seed}
    data = json.loads(report.read_text(encoding="utf-8"))
    data["seed"] = seed
    return data


def load_existing(args):
    folder = pathlib.Path(args.project).parent / "Saved" / "AutoPlay"
    results = []
    for report in sorted(folder.glob(f"{args.tag}_*.json")):
        data = json.loads(report.read_text(encoding="utf-8"))
        data["seed"] = report.stem.rsplit("_", 1)[-1]
        results.append(data)
    return results


def write_markdown(results, path):
    order = {"Easy": 0, "Normal": 1, "Hard": 2}
    profiles = {"masher": 0, "novice": 1, "average": 2, "skilled": 3}
    groups = {}
    for result in results:
        key = (result.get("difficulty", "?"), result.get("profile", "?"), result.get("class", "?").replace("Class_", ""))
        groups.setdefault(key, []).append(result)
    lines = ["| Difficulty | Player | Class | Finished | Deaths (avg / max) | Minutes (avg) | Final level |",
             "|---|---|---|---|---|---|---|"]
    for key in sorted(groups, key=lambda k: (order.get(k[0], 9), profiles.get(k[1], 9), k[2])):
        runs = groups[key]
        done = sum(1 for r in runs if r.get("result") == "completed")
        deaths = [r.get("deaths", 0) for r in runs]
        minutes = [r.get("gameSeconds", 0) / 60 for r in runs]
        levels = [r.get("level", 0) for r in runs]
        lines.append(f"| {key[0]} | {key[1]} | {key[2]} | {done}/{len(runs)} | {sum(deaths) / len(runs):.1f} / {max(deaths)} | "
                     f"{sum(minutes) / len(runs):.1f} | {sum(levels) / len(runs):.1f} |")
    pathlib.Path(path).write_text("\n".join(lines) + "\n", encoding="utf-8")


def summarise(results):
    groups = {}
    for result in results:
        key = (result.get("difficulty", "?"), result.get("profile", "?"), result.get("class", "?").replace("Class_", ""))
        groups.setdefault(key, []).append(result)

    print(f"{'difficulty':10} {'profile':8} {'class':9} {'runs':>4} {'done':>4} {'deaths avg/max':>15} {'minutes':>8} {'level':>6}")
    for key in sorted(groups):
        runs = groups[key]
        done = sum(1 for r in runs if r.get("result") == "completed")
        deaths = [r.get("deaths", 0) for r in runs]
        minutes = [r.get("gameSeconds", 0) / 60 for r in runs]
        levels = [r.get("level", 0) for r in runs]
        print(f"{key[0]:10} {key[1]:8} {key[2]:9} {len(runs):4} {done:4} {sum(deaths) / len(runs):9.1f}/{max(deaths):<5} {sum(minutes) / len(runs):8.1f} {sum(levels) / len(runs):6.1f}")

    failures = [r for r in results if r.get("result") != "completed"]
    for failure in failures:
        print(f"NOT FINISHED: {failure.get('difficulty')} {failure.get('profile')} {failure.get('class')} seed {failure.get('seed')}: "
              f"{failure.get('result')} on {failure.get('currentQuest')} after {failure.get('deaths')} deaths")
    return not failures


def main():
    args = parse_args()
    if args.summarize_only:
        results = load_existing(args)
    else:
        jobs = [(d, p, c, s) for d in args.difficulty for p in args.profile for c in args.classes for s in args.seeds]
        print(f"Running {len(jobs)} playtests, {args.parallel} at a time...")
        with concurrent.futures.ThreadPoolExecutor(max_workers=args.parallel) as pool:
            results = list(pool.map(lambda job: run_one(args, *job), jobs))
    if args.markdown:
        write_markdown(results, args.markdown)
    sys.exit(0 if summarise(results) else 1)


if __name__ == "__main__":
    main()
