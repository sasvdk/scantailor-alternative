"""Turns the errors in a build or test log into workflow annotations.

The logs of a public repository can be read only when signed in, but annotations can be read by
anyone through the GitHub API, so whoever fixes a failure sees the compiler and test messages.
"""
import re
import sys

ERROR = re.compile(r"error|undefined reference|ld: |FAILED|\*\*\*Exception|Timeout")
TEST_LINE = re.compile(r"^\s*\d+/\d+ Test\s+#\d+: (\S+)")
TEST_START = re.compile(r"^\s*Start\s+\d+: ")
NOISE = re.compile(r"propagateSizeHints|^\s*$|QObject::disconnect: wildcard|qt\.qpa\.fonts: Populating|qt\.svg: Cannot open")
MAX_ANNOTATIONS = 10  # GitHub keeps at most 10 error annotations per step
LINES_PER_ANNOTATION = 60
TAIL_LINES_PER_TEST = 30  # a failed check prints its reason last; the start is progress output
CHARS_PER_ANNOTATION = 12000


def escape(text):
    return text.replace("%", "%25").replace("\r", "").replace("\n", "%0A")


def emit(title, lines):
    print(f"::error title={title}::{escape(chr(10).join(line[:400] for line in lines))}")


def error_lines(lines):
    picked = []
    for index, line in enumerate(lines):
        if ERROR.search(line):
            # The line after a compiler error often holds the code it refers to.
            for neighbor in (index, index + 1):
                if neighbor < len(lines) and neighbor not in picked:
                    picked.append(neighbor)
    return [lines[index] for index in picked]


def failed_test_outputs(lines):
    """ctest --output-on-failure prints a failed test's output after its result line."""
    outputs = []
    current = None
    for line in lines:
        result = TEST_LINE.match(line)
        if result or TEST_START.match(line) or line.startswith("The following tests FAILED"):
            current = None
        if result and ("Failed" in line or "Exception" in line or "Timeout" in line):
            current = [line]
            outputs.append(current)
        elif current is not None and not NOISE.search(line):
            current.append(line)
    return outputs


def pack_test_outputs(outputs):
    """Several short failures share one annotation, because GitHub keeps only 10 per step."""
    groups = []
    size = CHARS_PER_ANNOTATION
    for output in outputs:
        trimmed = [output[0]] + output[1:][-TAIL_LINES_PER_TEST:]
        length = sum(min(len(line), 400) + 1 for line in trimmed)
        if size + length > CHARS_PER_ANNOTATION:
            groups.append([])
            size = 0
        groups[-1].extend(trimmed)
        size += length
    return groups


def main(path, title, mode="errors"):
    try:
        with open(path, encoding="utf-8", errors="replace") as log:
            lines = [line.rstrip("\n") for line in log]
    except OSError:
        return
    # The end of a log that says why it stopped in its own words (a library's build log from vcpkg).
    if mode == "tail":
        emit(title, lines[-LINES_PER_ANNOTATION:])
        return
    if title == "test":
        groups = pack_test_outputs(failed_test_outputs(lines))
    else:
        found = error_lines(lines)
        groups = [found[start:start + LINES_PER_ANNOTATION] for start in range(0, len(found), LINES_PER_ANNOTATION)]
    for number, group in enumerate(groups[:MAX_ANNOTATIONS], 1):
        emit(f"{title} {number}/{len(groups)}", group)


if __name__ == "__main__":
    main(*sys.argv[1:4])
