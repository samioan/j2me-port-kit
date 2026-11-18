"""The names the rescued dev tools used from a game's old tools/check_engine.py, from the kit."""
from types import SimpleNamespace

from . import javatools, oracle
from .config import game_module
from .script import write_script


def check_engine_ns(port):
    sc = game_module(port, "scenarios")
    return SimpleNamespace(STUBS=javatools.cache() / "midp-stubs", EXTRACTED=port.extracted,
                           compile_oracle=lambda adapter, tool: oracle.compile_oracle(port, adapter, tool),
                           rewrite_system=oracle.rewrite_system, write_script=write_script, scenario=sc.scenario,
                           SYS_PROPS={**oracle.oracle_props(port.oracle), **sc.SYS_PROPS})
