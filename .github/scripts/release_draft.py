"""Small steps of the release workflows (release.yml, release-macos.yml), kept here so they can be tried locally.

  release_draft.py check-version <tag or ""> <version.h.in> <release notes>
      The tag (v1.0.N) must name the version in version.h.in, and the release notes must start with it. Without a
      tag (a test run) only the version and the notes are compared.
  release_draft.py sums <old SHA256SUMS.txt or ""> <file>...
      Prints SHA256SUMS.txt: the old lines of other files, plus a line for each given file. The Windows/Linux and
      the Mac workflow each add their own files to the same draft, in either order.
  release_draft.py body <tag> <commit> <label>=<run url> <SHA256SUMS.txt> <old body file or "">
      Prints the draft's text. An old body keeps everything outside the generated part, so text the user has
      already pasted into the draft survives when the Mac zip arrives later, and the runs it names: each
      workflow adds its own run ("Windows and Linux=...", "Mac=...").
"""
import hashlib
import os
import re
import sys

BEGIN = "<!-- checksums: written by the release workflow -->"
END = "<!-- end of checksums -->"
REPOSITORY = "sasvdk/scantailor-alternative"


def version_in_header(path):
    with open(path, encoding="utf-8") as header:
        match = re.search(r'^#define VERSION "([^"]+)"', header.read(), re.MULTILINE)
    if not match:
        sys.exit(f"no VERSION in {path}")
    return match.group(1)


def check_version(tag, header_path, notes_path):
    version = version_in_header(header_path)
    with open(notes_path, encoding="utf-8-sig") as notes:
        first_line = notes.readline().strip()
    problems = []
    if tag and tag != "v" + version:
        problems.append(f"tag {tag} does not match VERSION {version} in {header_path}")
    if first_line != f"# ScanTailor Alternative {version}":
        problems.append(f'{notes_path} starts with "{first_line}", not "# ScanTailor Alternative {version}"')
    if problems:
        sys.exit("\n".join(problems))
    print(version)


def sha256_of(path):
    digest = hashlib.sha256()
    with open(path, "rb") as source:
        for block in iter(lambda: source.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def read_sums(path):
    sums = {}
    if path and os.path.exists(path):
        with open(path, encoding="utf-8") as old:
            for line in old:
                match = re.match(r"^([0-9a-f]{64})  (\S.*)$", line.rstrip("\n"))
                if match:
                    sums[match.group(2)] = match.group(1)
    return sums


def sums(old_path, files):
    lines = read_sums(old_path)
    for path in files:
        lines[os.path.basename(path)] = sha256_of(path)
    # The format of sha256sum, so "sha256sum -c SHA256SUMS.txt" works next to the downloads.
    return "".join(f"{digest}  {name}\n" for name, digest in sorted(lines.items()))


def runs_in(old_body):
    runs = {}
    if BEGIN in old_body:
        for match in re.finditer(r"^- (.+?) run: (\S+)$", old_body[old_body.index(BEGIN):], re.MULTILINE):
            runs[match.group(1)] = match.group(2)
    return runs


def generated_part(tag, commit, runs, sums_path):
    checksums = read_sums(sums_path)
    names = sorted(checksums)
    mac_note = "" if any("macos" in name for name in names) else (
        "\nThe Mac zip is added when the Mac build has run (release-macos workflow); publish only once it is here.\n")
    rows = "\n".join(f"| `{name}` | `{checksums[name]}` |" for name in names)
    run_lines = "\n".join(f"- {label} run: {url}" for label, url in sorted(runs.items()))
    return f"""{BEGIN}
## Downloads and checksums

Built by GitHub Actions from commit {commit} (tag `{tag}`):

{run_lines}
{mac_note}
| File | SHA-256 |
|---|---|
{rows}

Each file has a build attestation. To check where a download came from, with the GitHub CLI:

```
gh attestation verify <file> --repo {REPOSITORY} --source-ref refs/tags/{tag}
```

Without it, compare the SHA-256 with this table (`Get-FileHash` on Windows, `shasum -a 256` on a Mac,
`sha256sum` on Linux).
{END}"""


def body(tag, commit, run, sums_path, old_body_path):
    old = ""
    if old_body_path and os.path.exists(old_body_path):
        with open(old_body_path, encoding="utf-8") as source:
            old = source.read()
    label, _, url = run.partition("=")
    runs = runs_in(old)
    runs[label] = url
    part = generated_part(tag, commit, runs, sums_path)
    if BEGIN in old and END in old:
        start = old.index(BEGIN)
        end = old.index(END) + len(END)
        return old[:start] + part + old[end:]
    if old.strip():
        return old.rstrip("\n") + "\n\n" + part + "\n"
    return f"Release text: paste it here before publishing.\n\nTRS pixel check: (fill in before publishing)\n\n{part}\n"


def write(text):
    # Bytes, so the lines end in LF on every system ("sha256sum -c" does not accept CR).
    sys.stdout.buffer.write(text.encode("utf-8"))


def main(arguments):
    if len(arguments) >= 4 and arguments[0] == "check-version":
        check_version(arguments[1], arguments[2], arguments[3])
    elif len(arguments) >= 2 and arguments[0] == "sums":
        write(sums(arguments[1], arguments[2:]))
    elif len(arguments) == 6 and arguments[0] == "body":
        write(body(*arguments[1:]))
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
