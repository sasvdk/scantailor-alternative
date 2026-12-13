"""Runs each test that crashed under a debugger and prints the backtrace as a workflow annotation.

A crashing test leaves nothing but "SegFault" in the ctest log. The test is started again with the command and
environment ctest used, under lldb (macOS) or gdb (Linux), so the annotation names the function that crashed.
"""
import os
import re
import shlex
import shutil
import subprocess
import sys

CRASHED = re.compile(r"^\s*\d+/\d+ Test\s+#\d+: (\S+) .*(?:Exception|Bus error|Segmentation|Illegal|Abort)")
MAX_TESTS = 4
DEBUGGER_TIMEOUT_SECONDS = 240
TAIL_LINES = 45


def crashed_tests(log_path):
    try:
        with open(log_path, encoding="utf-8", errors="replace") as log:
            names = [match.group(1) for match in map(CRASHED.match, log) if match]
    except OSError:
        return []
    return names[:MAX_TESTS]


def command_and_environment(build_dir, name):
    """Reads the command line and the environment variables ctest has for one test."""
    listing = subprocess.run(["ctest", "--test-dir", build_dir, "-N", "-V", "-R", f"^{name}$"],
                             capture_output=True, text=True, check=False).stdout
    command = None
    environment = {}
    in_environment = False
    for line in listing.splitlines():
        text = re.sub(r"^\d+:\s?", "", line)
        if "Test command:" in text:
            command = shlex.split(text.split("Test command:", 1)[1].strip())
            in_environment = False
        elif "Environment variables:" in text:
            in_environment = True
        elif in_environment and "=" in text:
            key, value = text.strip().split("=", 1)
            environment[key] = value
        elif in_environment:
            in_environment = False
    return command, environment


def debugger_command(command):
    if shutil.which("lldb"):
        # -k runs after a crash, where the -o commands after "run" do not.
        return ["lldb", "--batch", "-o", "run", "-k", "bt 40", "-k", "quit", "--"] + command
    if shutil.which("gdb"):
        return ["gdb", "-batch", "-ex", "run", "-ex", "bt 40", "--args"] + command
    return None


def escape(text):
    return text.replace("%", "%25").replace("\r", "").replace("\n", "%0A")


def crash_lines(output):
    """The part of the debugger output from the stop on; the program's own messages before it are noise."""
    lines = [line[:300] for line in output.splitlines()]
    stops = [index for index, line in enumerate(lines) if "stop reason" in line or "received signal" in line]
    start = stops[0] - 1 if stops else max(0, len(lines) - TAIL_LINES)
    return lines[max(0, start):][:TAIL_LINES]


def main(build_dir, log_path):
    for name in crashed_tests(log_path):
        command, environment = command_and_environment(build_dir, name)
        wrapped = debugger_command(command) if command else None
        if not wrapped:
            print(f"::error title=backtrace {name}::no command or no debugger")
            continue
        try:
            result = subprocess.run(wrapped, capture_output=True, text=True, errors="replace", check=False,
                                    env={**os.environ, **environment}, timeout=DEBUGGER_TIMEOUT_SECONDS)
            output = result.stdout + result.stderr
        except subprocess.TimeoutExpired:
            output = "debugger timed out"
        print(f"::error title=backtrace {name}::{escape(chr(10).join(crash_lines(output)))}")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
