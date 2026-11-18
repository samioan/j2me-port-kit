"""The names the rescued dev tools used from a game's old tools/check_engine.py, from the kit."""
from types import SimpleNamespace

from . import javatools, oracle
from .config import game_module
from .script import write_script


def check_engine_ns(port):
    sc = game_module(port, "scenarios")
    return SimpleNamespace(CHECKS=port.tools / "reference_checks", STUBS=javatools.cache() / "midp-stubs",
                           EXTRACTED=port.extracted, rewrite_system=oracle.rewrite_system,
                           write_script=write_script, scenario=sc.scenario, SYS_PROPS=sc.SYS_PROPS)
