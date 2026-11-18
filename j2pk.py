#!/usr/bin/env python3
"""Entry point: python kit/j2pk.py <command>  (see j2pk/cli.py)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from j2pk.cli import main  # noqa: E402

if __name__ == "__main__":
    sys.exit(main())
