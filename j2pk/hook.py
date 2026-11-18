"""j2pk hook EVENT: Claude Code hooks (templates/game/.claude/settings.json). Reads the hook's JSON
on stdin; prints a PostToolUse decision when Claude should hear about something, else nothing.

  post-edit   after Edit/Write to tools/port_patches.py or tools/fixes.py: j2pk patches --check;
              a mismatch goes back to Claude at once, with the entry that broke
  post-shell  after a Bash/PowerShell command that uses /tmp: Git Bash's /tmp is not the temp
              folder Windows programs (Python, Java, CMake) see, so files appear to vanish

Never fails the tool call itself: errors in the hook are reported, exit code is 0.
"""
import json
import re
import sys
from pathlib import Path

PATCH_FILES = ("tools/port_patches.py", "tools/fixes.py")
TMP = re.compile(r"(?:^|[\s\"'=(:;|&>])/tmp(?:/|\b)")


def tell(reason: str, event: str = "PostToolUse") -> None:
    """PostToolUse reads decision/reason; PostToolUseFailure takes additionalContext."""
    if event == "PostToolUse":
        out = {"decision": "block", "reason": reason}
    else:
        out = {"hookSpecificOutput": {"hookEventName": event, "additionalContext": reason}}
    print(json.dumps(out))


def main(_port, argv) -> int:
    event = argv[0] if argv else ""
    try:
        data = json.loads(sys.stdin.buffer.read().decode("utf-8", "replace") or "{}")
    except ValueError:
        return 0
    tool_input = data.get("tool_input") or {}
    if event == "post-edit":
        path = str(tool_input.get("file_path") or tool_input.get("notebook_path") or "").replace("\\", "/")
        if not path.endswith(PATCH_FILES):
            return 0
        from . import config, patches
        try:
            port = config.load(Path(path).parent.parent)
        except SystemExit:
            return 0
        ok, lines = patches.check(port)
        if not ok:
            tell("j2pk patches --check after this edit:\n" + "\n".join(lines[:12]))
        return 0
    if event == "post-shell":
        command = str(tool_input.get("command") or "")
        if TMP.search(command):
            tell("This command uses /tmp. In Git Bash /tmp is not the temp folder that Windows programs "
                 "(python, java, cmake) see, so files written there seem to vanish or come from an old run. "
                 "Use the session scratchpad or <id>/analysis instead.", data.get("hook_event_name") or "PostToolUse")
        return 0
    print(f"unknown hook event {event!r}", file=sys.stderr)
    return 0
