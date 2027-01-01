#!/usr/bin/env python3
"""Keep the Debian package installable across Qt 6 runtime package renames.

The release package is built on Ubuntu 24.04, where dpkg-shlibdeps names the
Qt 6 runtime libraries with the 64-bit time_t suffix, for example
libqt6gui6t64. Ubuntu 25.04 and later ship libqt6gui6 and libqt6widgets6
again without that suffix and without a Provides entry for the t64 name, so a
package that names only the t64 packages cannot be installed there. On amd64
the t64 rename did not change the ABI, and Ubuntu 24.04's t64 packages provide
the unsuffixed names, so each such dependency accepts either package name.
"""

from __future__ import annotations

import re
import sys

_TERM = re.compile(
    r"^(?P<name>[a-z0-9][a-z0-9+.-]+)(?P<qualifier>:[a-z0-9-]+)?"
    r"(?P<restriction>\s*\(.*\))?$"
)
_QT6_T64_NAME = re.compile(r"^(?P<base>libqt6[a-z0-9+.-]*[0-9])t64$")


class DependsError(ValueError):
    """The Depends field cannot be parsed safely."""


def _alternative_name(alternative: str) -> str:
    match = _TERM.match(alternative)
    if match is None:
        raise DependsError(f"unsupported dependency term: {alternative!r}")
    return match.group("name")


def _unsuffixed_alternative(alternative: str) -> str | None:
    match = _TERM.match(alternative)
    if match is None:
        raise DependsError(f"unsupported dependency term: {alternative!r}")
    renamed = _QT6_T64_NAME.match(match.group("name"))
    if renamed is None:
        return None
    return (
        renamed.group("base")
        + (match.group("qualifier") or "")
        + (match.group("restriction") or "")
    )


def accept_renamed_qt6_packages(depends: str) -> str:
    """Returns `depends` with an unsuffixed alternative for each libqt6*t64."""
    terms = [term.strip() for term in depends.split(",")]
    if not depends.strip() or any(not term for term in terms):
        raise DependsError("Depends field has an empty term")

    rewritten: list[str] = []
    for term in terms:
        alternatives = [item.strip() for item in term.split("|")]
        if any(not item for item in alternatives):
            raise DependsError(f"dependency has an empty alternative: {term!r}")
        names = {_alternative_name(item) for item in alternatives}
        result: list[str] = []
        for item in alternatives:
            result.append(item)
            unsuffixed = _unsuffixed_alternative(item)
            if unsuffixed is None:
                continue
            unsuffixed_name = _alternative_name(unsuffixed)
            if unsuffixed_name not in names:
                names.add(unsuffixed_name)
                result.append(unsuffixed)
        rewritten.append(" | ".join(result))
    return ", ".join(rewritten)


def main(argv: list[str]) -> int:
    if len(argv) != 2:
        print(f"usage: {argv[0]} DEPENDS", file=sys.stderr)
        return 2
    try:
        print(accept_renamed_qt6_packages(argv[1]))
    except DependsError as error:
        print(f"debian_runtime_depends: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
