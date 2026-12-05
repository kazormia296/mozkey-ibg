#!/usr/bin/env python3
"""Fail-closed, read-only Mozkey IbG Windows release source identity checks.

No remote API calls, source writes, or dependency installation.
This is not a cryptographic provenance proof, and not a release approval.
"""
from __future__ import annotations

import argparse
import json
import pathlib
import re
import subprocess
import sys

from artifact_name import ReleaseTarget, artifact_name

EXPECTED_ORIGIN = re.compile(
    r"^(?:https://github\.com/|git@github\.com:|ssh://git@github\.com/)"
    r"kazormia296/mozkey-ibg(?:\.git)?/?$", re.I
)
# Mozkey IbG's own identity.  The upstream Mozkey values must never appear in
# the fork's installer sources: both products are installable side by side.
EXPECTED_UPGRADE_CODE = "422E6070-C76C-4F9B-96BE-FD9569E4B762"
UPSTREAM_UPGRADE_CODE = "DD94B570-B5E2-4100-9D42-61930C611D8A"
EXPECTED_PRODUCT_NAME = "Mozkey IbG"
EXPECTED_MANUFACTURER = "Grimodex"
VERSION_KEYS = (
    "MOZKEY_RELEASE_VERSION_MAJOR",
    "MOZKEY_RELEASE_VERSION_MINOR",
    "MOZKEY_RELEASE_VERSION_PATCH",
)


def require(ok: bool, message: str) -> None:
    if not ok:
        raise ValueError(message)


def load_release_parts(version_file: pathlib.Path) -> tuple[int, int, int]:
    contents = version_file.read_text(encoding="utf-8-sig")
    parts: list[int] = []
    for key in VERSION_KEYS:
        vals = re.findall(rf"^{re.escape(key)}[ \t]*=[ \t]*(\d+)[ \t]*$", contents, re.M)
        require(len(vals) == 1, f"Expected exactly one simple {key} assignment")
        require(str(int(vals[0])) == vals[0], f"Noncanonical value for {key}")
        parts.append(int(vals[0]))
    major, minor, patch = parts
    require(0 <= major <= 155 and 0 <= minor <= 255 and 0 <= patch <= 65535,
            "Release version exceeds Mozkey MSI version limits")
    return tuple(parts)  # type: ignore[return-value]


def parse_version(value: str) -> tuple[int, int, int]:
    require(bool(re.fullmatch(r"(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)", value)),
            "Expected canonical X.Y.Z version, with no v prefix or leading zeros")
    return tuple(int(n) for n in value.split("."))  # type: ignore[return-value]


def check_dictionary_notices(repo: pathlib.Path) -> None:
    """Check the displayed source identities against the release dictionary lock.

    This is a documentation consistency check, not a license or provenance
    determination. A new source or notice layout requires an explicit review.
    """
    lock = json.loads((repo / "tools/dictionary/daily_sources.lock.json").read_text(
        encoding="utf-8-sig"))
    require(isinstance(lock, dict) and
            lock.get("schema_version") == "mozkey.daily_dictionary_source_lock.v2" and
            set(lock) == {"schema_version", "profiles", "sources"},
            "Release dictionary lock schema changed; review notices")
    profiles = lock["profiles"]
    sources = lock["sources"]
    release_ids = {
        "merge-ut-dictionaries", "mozcdic-ut-place-names",
        "mozcdic-ut-sudachidict", "mozcdic-ut-personal-names",
        "jawiki-dump-index",
    }
    nico_id = "dic-nico-intersection-pixiv"
    require(isinstance(profiles, dict) and
            set(profiles) == {"release-approved-only", "local-evaluation"} and
            isinstance(sources, dict) and set(sources) == release_ids | {nico_id},
            "Release dictionary sources changed; review notices")
    public = profiles["release-approved-only"]
    local = profiles["local-evaluation"]
    public_ids = public.get("source_ids") if isinstance(public, dict) else None
    local_ids = local.get("source_ids") if isinstance(local, dict) else None
    require(isinstance(public_ids, list) and all(isinstance(item, str) for item in public_ids) and
            nico_id not in public_ids,
            "Nico/Pixiv must remain excluded from the release profile")
    require(len(public_ids) == len(release_ids) and set(public_ids) == release_ids and
            isinstance(local_ids, list) and all(isinstance(item, str) for item in local_ids) and
            len(local_ids) == len(release_ids) + 1 and set(local_ids) == release_ids | {nico_id},
            "Release dictionary profile sources changed; review notices")
    notice = (repo / "src/data/installer/DICTIONARY_NOTICES.md").read_text(
        encoding="utf-8-sig")
    parts = re.split(r"^#{2,6} ([^\n]+)\n", notice, flags=re.M)
    sections: dict[str, str] = {}
    for heading, body in zip(parts[1::2], parts[2::2]):
        require(heading not in sections, f"Duplicate dictionary notice section: {heading}")
        sections[heading] = body

    def field(heading: str, label: str, expected: str) -> None:
        require(heading in sections, f"Missing dictionary notice section: {heading}")
        values = re.findall(rf"^- {re.escape(label)}:[ \t]*(?:\n[ \t]+)?([^\n]*)$",
                            sections[heading], re.M)
        require(values == [expected],
                f"Dictionary notice mismatch: {heading} / {label}; "
                f"expected {expected!r}, found {values!r}")

    def revision(heading: str, value: str) -> None:
        require(isinstance(value, str) and bool(re.fullmatch(r"[0-9a-f]{40}", value)),
                f"Invalid locked revision: {heading}")
        field(heading, "Locked revision", f"`{value}`")

    def source(heading: str, label: str, source_id: str) -> None:
        entry = sources[source_id]
        require(isinstance(entry, dict) and entry.get("release_approved") is True and
                entry.get("local_evaluation_only") is False and
                isinstance(entry.get("repository"), str),
                f"Invalid release dictionary source: {source_id}")
        field(heading, label, entry["repository"].removesuffix(".git"))
        revision(heading, entry.get("revision"))

    source("merge-ut-dictionaries — dictionary construction", "Source",
           "merge-ut-dictionaries")
    child_sections = {
        "mozcdic-ut-place-names": ("Place names / Japan Post postal-code data", "Source"),
        "mozcdic-ut-sudachidict": ("SudachiDict-derived entries", "Converted dictionary"),
    }
    for source_id, (heading, label) in child_sections.items():
        source(heading, label, source_id)
    source("Personal names", "Source", "mozcdic-ut-personal-names")

    heading = "Japanese Wikipedia index used for cost calculation"
    wiki = sources["jawiki-dump-index"]
    payload = wiki.get("payloads", {}).get("multistream_index") if isinstance(wiki, dict) else None
    require(isinstance(wiki, dict) and wiki.get("release_approved") is True and
            wiki.get("local_evaluation_only") is False and isinstance(payload, dict) and
            isinstance(wiki.get("version"), str) and
            bool(re.fullmatch(r"[0-9]{8}", wiki["version"])) and
            isinstance(payload.get("path"), str) and isinstance(payload.get("url"), str) and
            isinstance(payload.get("sha256"), str) and
            bool(re.fullmatch(r"[0-9A-Fa-f]{64}", payload["sha256"])),
            "Invalid release Wikipedia source lock")
    field(heading, "Snapshot", f"`{wiki['version']}`")
    field(heading, "Locked file", f"`{payload['path']}`")
    field(heading, "Source URL", payload["url"])
    field(heading, "Locked SHA-256", f"`{payload['sha256']}`")

    heading = "Nico Nico Encyclopedia / pixiv Encyclopedia intersection"
    nico = sources[nico_id]
    require(isinstance(nico, dict) and nico.get("release_approved") is False and
            nico.get("local_evaluation_only") is True and
            isinstance(nico.get("repository"), str) and
            isinstance(nico.get("revision"), str) and
            bool(re.fullmatch(r"[0-9a-f]{40}", nico["revision"])),
            "Nico/Pixiv must remain local-evaluation-only")
    require("**Not included in Mozkey IbG public artifacts.**" in sections.get(heading, "") and
            "`release-approved-only` profile excludes this source" in sections.get(heading, ""),
            "Nico/Pixiv notice must state its public-artifact exclusion")
    field(heading, "Original project", nico["repository"].removesuffix(".git"))
    local_pins = re.findall(r"^\s*\(local-evaluation pin: `([^`]+)`\)$",
                            sections[heading], re.M)
    require(local_pins == [nico["revision"]],
            f"Dictionary notice mismatch: {heading} / local-evaluation pin; "
            f"expected {nico['revision']!r}, found {local_pins!r}")


def check_contract(repo: pathlib.Path, requested_version: str) -> dict:
    parts = load_release_parts(repo / "src/version.bzl")
    expected = parse_version(requested_version)
    require(parts == expected, f"Source version {parts} differs from requested {expected}")
    msi_version = f"{100 + parts[0]}.{parts[1]}.{parts[2]}"

    config = (repo / "src/config.bzl").read_text(encoding="utf-8-sig")
    require(bool(re.search(r'^BRANDING\s*=\s*"Mozc"\s*$', config, re.M)),
            "Installer Bazel branding has changed; review before release")
    build = (repo / "src/win32/installer/BUILD.bazel").read_text(encoding="utf-8-sig")
    require('_MSI_FILE = "Mozc64.msi" if BRANDING == "Mozc"' in build,
            "Installer output contract changed")
    # Mozkey IbG packages the runtime generated by
    # tools/release/prepare_windows_zenz_runtime.py, not checked-in binaries.
    require('"//win32/installer/zenz_runtime:llama_server"' in build,
            "Installer no longer declares llama-server input")
    require('"//win32/installer/zenz_runtime:normalized_model"' in build,
            "Installer no longer declares Zenz model input")

    wxs = (repo / "src/win32/installer/installer_oss_64bit.wxs").read_text(encoding="utf-8-sig")
    require(f'<Package Name="{EXPECTED_PRODUCT_NAME}" ' in wxs and
            bool(re.search(r'<Package [^>]*\bManufacturer="' +
                           re.escape(EXPECTED_MANUFACTURER) + '"', wxs)),
            "WiX product identity changed")
    install_script = (repo / "src/win32/installer/build_installer.py").read_text(encoding="utf-8-sig")
    require(EXPECTED_UPGRADE_CODE in install_script,
            "WiX UpgradeCode source identity changed")
    require(UPSTREAM_UPGRADE_CODE not in install_script,
            "Installer names the upstream Mozkey UpgradeCode")
    require("version.GetMozkeyMsiVersion()" in install_script,
            "WiX installer no longer uses Mozkey MSI version mapping")
    lock = json.loads((repo / "src/zenz_runtime/llama_runtime.lock.json").read_text(encoding="utf-8-sig"))
    require(bool(re.fullmatch(r"[0-9a-fA-F]{64}", lock["model"]["sha256"])),
            "Missing pinned model hash")
    for arch in ("x64", "arm64"):
        require(bool(re.fullmatch(r"[0-9a-fA-F]{64}", lock["windows"][arch]["sha256"])),
                f"Missing pinned Windows {arch} llama-server hash")
    require(lock["model"]["windows_file"] ==
            "src/win32/installer/zenz_runtime/models/zenz-v3.2-small-Q5_K_M.gguf",
            "Pinned model path changed")
    for arch in ("x64", "arm64"):
        require(lock["windows"][arch]["path"] ==
                f"src/win32/installer/zenz_runtime/{arch}/llama-server.exe",
                f"Pinned {arch} runtime path changed")
        require(lock["windows"][arch].get("pe_machine", "").lower() ==
                {"x64": "0x8664", "arm64": "0xaa64"}[arch],
                f"Pinned {arch} PE architecture changed")
    check_dictionary_notices(repo)
    return {
        "dictionary_notices_match_lock": True,
        "release_version": requested_version,
        "expected_release_filenames": {
            "windows_x64": artifact_name(requested_version, ReleaseTarget("windows", "x64", "msi")),
            "windows_arm64": artifact_name(requested_version, ReleaseTarget("windows", "arm64", "msi")),
            "macos_arm64": artifact_name(requested_version, ReleaseTarget("macos", "arm64", "pkg")),
        },
        "expected_msi_product_version": msi_version,
        "product_name": EXPECTED_PRODUCT_NAME,
        "manufacturer": EXPECTED_MANUFACTURER,
        "upgrade_code": EXPECTED_UPGRADE_CODE,
        "model_sha256": lock["model"]["sha256"].upper(),
        "llama_x64_sha256": lock["windows"]["x64"]["sha256"].upper(),
        "llama_arm64_sha256": lock["windows"]["arm64"]["sha256"].upper(),
    }


def git_run(repo: pathlib.Path, *args: str) -> str:
    p = subprocess.run(["git", "-C", str(repo), *args], capture_output=True, text=True,
                       encoding="utf-8", errors="replace", check=False)
    require(p.returncode == 0, f"git {' '.join(args)} failed: {p.stderr.strip()}")
    return p.stdout.strip()


def check_git(repo: pathlib.Path, expected_sha: str) -> dict:
    require(bool(re.fullmatch(r"[0-9a-fA-F]{40}", expected_sha)), "Invalid expected SHA")
    origin = git_run(repo, "remote", "get-url", "origin")
    require(bool(EXPECTED_ORIGIN.fullmatch(origin)), f"Unexpected Git remote: {origin}")
    sha = git_run(repo, "rev-parse", "HEAD")
    require(sha.lower() == expected_sha.lower(), "Git checkout does not match workflow source SHA")
    # Only tracked changes: untracked/generated dictionary inputs will be checked separately.
    require(not git_run(repo, "status", "--porcelain", "--untracked-files=no"),
            "Tracked source modifications detected before release build")
    return {"source_sha": sha, "remote": origin}


def main(argv: list[str] | None = None) -> int:
    p = argparse.ArgumentParser()
    p.add_argument("--repo", type=pathlib.Path, default=pathlib.Path(__file__).resolve().parents[2])
    p.add_argument("--version", required=True)
    p.add_argument("--expected-sha", required=True)
    p.add_argument("--output", type=pathlib.Path)
    args = p.parse_args(argv)
    try:
        repo = args.repo.resolve(strict=True)
        info = check_contract(repo, args.version)
        info.update(check_git(repo, args.expected_sha))
        if args.output is not None:
            args.output.parent.mkdir(parents=True, exist_ok=True)
            args.output.write_text(json.dumps(info, indent=2, sort_keys=True) + "\n", encoding="utf-8")
        print("MOZKEY_RELEASE_SOURCE_CONTRACT=PASS")
        print(f"SourceSHA={info['source_sha']}")
        print(f"ReleaseVersion={info['release_version']}")
        print(f"MsiProductVersion={info['expected_msi_product_version']}")
        return 0
    except (OSError, ValueError, KeyError, TypeError, json.JSONDecodeError) as exc:
        print(f"MOZKEY_RELEASE_SOURCE_CONTRACT=FAIL: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
