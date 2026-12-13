"""Turns the errors in a build or test log into workflow annotations.

The logs of a public repository can be read only when signed in, but annotations can be read by
anyone through the GitHub API, so whoever fixes a failure sees the compiler and test messages.
"""
import re
import sys

PATTERN = re.compile(r"error|undefined reference|ld: |FAILED|\*\*\*Failed|\*\*\*Exception|Timeout|failed")
LINES_PER_ANNOTATION = 25
MAX_ANNOTATIONS = 8


def escape(text):
    return text.replace("%", "%25").replace("\r", "").replace("\n", "%0A")


def main(path, title):
    try:
        with open(path, encoding="utf-8", errors="replace") as log:
            lines = [line.rstrip("\n") for line in log]
    except OSError:
        return
    hits = [index for index, line in enumerate(lines) if PATTERN.search(line)]
    picked = []
    for index in hits:
        # The line after a compiler error often holds the code it refers to.
        for neighbor in (index, index + 1):
            if neighbor < len(lines) and neighbor not in picked:
                picked.append(neighbor)
    chunks = [picked[start:start + LINES_PER_ANNOTATION] for start in range(0, len(picked), LINES_PER_ANNOTATION)]
    for number, chunk in enumerate(chunks[:MAX_ANNOTATIONS], 1):
        text = "\n".join(lines[index][:400] for index in chunk)
        print(f"::error title={title} {number}/{len(chunks)}::{escape(text)}")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
