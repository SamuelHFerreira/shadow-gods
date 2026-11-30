"""Command line: each command lives in its own module, which exposes register(subparsers).

A module registers one or more sub-commands and sets `func` on its parser; main() dispatches.
Modules that are missing or fail to import are reported, so one broken area never hides the rest.
"""
import argparse
import importlib
import sys

# Modules that contribute commands, in help order.
COMMAND_MODULES = (
    "sgde.reference",   # refs index | board | show | propose
    "sgde.blueprint",   # blueprint check | show | emit-cpp
    "sgde.specs",       # build <spec|dir>
    "sgde.preview",     # preview <glb>
)


def build_parser():
    parser = argparse.ArgumentParser(prog="sgde", description="shadow-god-design-engine: Shadow Gods' asset design toolkit.")
    subparsers = parser.add_subparsers(dest="command", metavar="<command>")
    problems = []
    for name in COMMAND_MODULES:
        try:
            module = importlib.import_module(name)
        except ImportError as error:
            problems.append(f"{name}: {error}")
            continue
        register = getattr(module, "register", None)
        if register:
            register(subparsers)
    return parser, problems


def main(argv=None):
    parser, problems = build_parser()
    args = parser.parse_args(argv)
    if not getattr(args, "func", None):
        parser.print_help()
        for problem in problems:
            print(f"(unavailable: {problem})", file=sys.stderr)
        return 2
    return args.func(args) or 0
