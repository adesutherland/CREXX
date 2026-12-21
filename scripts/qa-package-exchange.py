"""Exchange attested, independently reusable cREXX inputs with GHCR.

The packaging tool owns key derivation, ABI validation and atomic extraction.
Only a signed, inspected existing tag can satisfy a missing publication input.
"""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

GENERATIONS = {"compiler-g0", "toolchain-g1", "toolchain-g2"}

# Only the package CLI's fixed failure codes are safe to report. Registry
# messages and exception details can contain credentials or archive data.
PACKAGE_ERRORS = {
    "cpu": "missing or incompatible host CPU features or manifest",
    "isa": "missing or incompatible instruction set evidence",
    "profile": "host OS, architecture or ABI mismatch",
    "stale": "stale or incompatible package metadata",
    "inventory": "package contents do not match the required inventory",
    "archive": "invalid archive or manifest",
    "io": "package I/O failure",
    "source": "unresolved source inputs",
}


class ExchangeError(Exception):
    """A diagnostic safe for the workflow log (never include credentials)."""


def command(*args, cwd=None, token=None, missing_ok=False):
    """Use stdin for registry login. Only gh needs the token in its environment."""
    env = dict(os.environ)
    if args[0] != "gh":
        env.pop("GH_TOKEN", None)
    # Bound transport retries only. Local inspection, hashing and extraction
    # run to completion even on a busy hosted runner.
    network = args[0] in ("gh", "oras") or args[:2] == ("git", "ls-remote")
    result = subprocess.run(args, cwd=cwd, input=token, text=True, encoding="utf-8", errors="replace",
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=300 if network else None, env=env)
    if result.returncode:
        if missing_ok and re.search(r"manifest unknown|name unknown|not found|\b404\b", result.stderr, re.I):
            return ""
        # Do not pass registry output, environment values or archive contents
        # to the runner's workflow command processor.
        is_package = args[:2] == (sys.executable, "scripts/qa-package.py")
        tool = args[2] if is_package else args[1]
        failure = f"{Path(args[0]).name} {tool} failed (exit {result.returncode})"
        if is_package:
            marker = re.fullmatch(r"QA_PACKAGE_ERROR:([a-z]{1,16})\r?\n?", result.stderr)
            if marker and marker[1] in PACKAGE_ERRORS:
                failure += f" [{marker[1]}] {PACKAGE_ERRORS[marker[1]]}"
        raise ExchangeError(failure)
    return result.stdout.strip()


def package(operation, *args):
    return command(sys.executable, "scripts/qa-package.py", operation, *args)


def parser_revision(profile, publish, directory, kinds):
    if profile.startswith("windows-") or set(kinds) <= GENERATIONS:
        return "disabled"
    if publish:
        revision = (directory / "parser-revision").read_text().strip()
    else:
        revision = os.getenv("REQUESTED_PARSER") or os.getenv("CREXX_QA_DSL_REVISION")
        if not revision:
            ref = command("git", "ls-remote", "https://github.com/adesutherland/DSL-Syntax-Highlighter.git",
                          "refs/heads/develop")
            revision = ref.partition("\t")[0]
    if not re.fullmatch("[a-f0-9]{40}", revision):
        raise ExchangeError("unresolved parser revision")
    return revision


def verify(archive, repo, *, current=False):
    command("gh", "attestation", "verify", archive, "--repo", repo,
            "--signer-workflow", f"{repo}/.github/workflows/build.yml",
            "--source-ref", "refs/heads/develop",
            *(["--source-digest", os.environ["GITHUB_SHA"]] if current else []))


def publication_allowed(kinds):
    """Only build.yml may publish. Dispatch is limited to approved generations."""
    if os.getenv("GITHUB_REF") != "refs/heads/develop":
        return False
    workflow = f"{os.environ['GITHUB_REPOSITORY']}/.github/workflows/build.yml@refs/heads/develop"
    if os.getenv("GITHUB_WORKFLOW_REF") != workflow:
        return False
    if os.getenv("GITHUB_EVENT_NAME") == "push":
        return True
    if (os.getenv("GITHUB_EVENT_NAME") != "workflow_dispatch"
            or not set(kinds) <= GENERATIONS):
        return False
    event = json.loads(Path(os.environ["GITHUB_EVENT_PATH"]).read_text(encoding="utf-8"))
    return event.get("inputs", {}).get("lane") in ("qa-generations", "qa-generations-fresh")


def exchange(kind, profile, publish, directory, work):
    repo = os.environ["GITHUB_REPOSITORY"]
    key = package("key", kind)
    if not re.fullmatch("[a-f0-9]{64}", key):
        raise ExchangeError("invalid package key")
    image = f"ghcr.io/{repo.lower()}/qa-{kind}"
    tag = f"{image}:{profile}-{key}"
    file = kind + ".tar.gz"
    work.mkdir()
    digest = ""
    pushed = False
    archive = directory / file
    for attempt in range(2):
        try:
            # A timed-out upload may already have committed the tag. Resolve
            # before sending it again. Once known, pin the digest on retries.
            if not digest:
                digest = command("oras", "resolve", tag, missing_ok=True)
            if not digest:
                if not publish:
                    raise ExchangeError("no matching tag")
                if not archive.is_file():
                    raise ExchangeError("no verified tag and no archive to publish")
                verify(archive, repo, current=True)
                package("inspect", kind, archive, work / f"inspect-{attempt}")
                pushed = True
                command("oras", "push", tag, "--annotation", f"org.opencontainers.image.source={os.environ['GITHUB_SERVER_URL']}/{repo}",
                        "--annotation", f"org.opencontainers.image.revision={os.environ['GITHUB_SHA']}",
                        file + ":application/gzip", cwd=directory)
                digest = command("oras", "resolve", tag)
            if not re.fullmatch("sha256:[0-9a-f]{64}", digest):
                raise ExchangeError("invalid registry digest")
            # Never read a partial download. Verify the retrieved bytes even
            # when this job just uploaded them.
            download = work / f"retrieved-{attempt}"
            command("oras", "pull", f"{image}@{digest}", "--output", download)
            retrieved = download / file
            verify(retrieved, repo, current=pushed)
            break
        except subprocess.TimeoutExpired as error:
            if not publish or attempt or error.cmd[0] not in ("oras", "gh"):
                raise
            print(f"::notice::{profile} {kind} publication timed out, retrying once")
    if pushed:
        with retrieved.open("rb") as first, (directory / file).open("rb") as second:
            if hashlib.file_digest(first, "sha256").digest() != hashlib.file_digest(second, "sha256").digest():
                raise ExchangeError("publication readback mismatch")
    if publish:
        package("inspect", kind, retrieved, work / "readback")
        state = "published" if pushed else "unchanged"
    else:
        try:
            package("unpack", kind, retrieved, directory / kind)
        except ExchangeError as error:
            # Keep the immutable, syntax-checked reference for diagnosis,
            # separate from the digests of successfully restored inputs.
            raise ExchangeError(f"{error} at {digest}") from None
        state = "hit"
    return state, digest, f"{state} `{tag}` at `{digest}`"


def main():
    profile = os.environ["CREXX_QA_PROFILE"]
    kinds = os.environ["KIND"].split()
    operation = os.environ["OPERATION"]
    if (operation not in ("restore", "publish") or not re.fullmatch("[a-z0-9_-]+", profile)
            or not kinds or len(set(kinds)) != len(kinds)
            or any(not re.fullmatch("[a-z][a-z0-9-]+", kind) for kind in kinds)):
        raise ExchangeError("invalid exchange request")
    publish = operation == "publish"
    if publish and not publication_allowed(kinds):
        raise ExchangeError("publication requires a build.yml develop push or approved generation dispatch")
    directory = Path(os.environ["DESTINATION"]).absolute()
    results = {"hit": [], "published": [], "unchanged": []}
    digests = {}
    parser = ""
    with tempfile.TemporaryDirectory(prefix="qa-oci-", dir=os.environ["RUNNER_TEMP"]) as temp:
        root = Path(temp)
        try:
            if not publish:
                directory.mkdir(parents=True, exist_ok=False)
            parser = parser_revision(profile, publish, directory, kinds)
            os.environ["CREXX_QA_DSL_REVISION"] = parser
            (root / "docker").mkdir()
            os.environ["DOCKER_CONFIG"] = str(root / "docker")
            command("oras", "login", "ghcr.io", "-u", os.environ["GITHUB_ACTOR"], "--password-stdin",
                    token=os.environ["GH_TOKEN"])
        except (ExchangeError, OSError, subprocess.TimeoutExpired) as exc:
            if publish:
                raise
            notice = str(exc) if isinstance(exc, ExchangeError) else type(exc).__name__
        else:
            notice = ""
        with Path(os.environ["GITHUB_STEP_SUMMARY"]).open("a", encoding="utf-8") as summary:
            for kind in kinds:
                try:
                    if notice:
                        raise ExchangeError(notice)
                    state, digest, message = exchange(kind, profile, publish, directory, root / kind)
                    results[state].append(kind)
                    digests[kind] = digest
                    print(message)
                except (ExchangeError, OSError, subprocess.TimeoutExpired) as exc:
                    reason = str(exc) if isinstance(exc, ExchangeError) else type(exc).__name__
                    if publish:
                        raise ExchangeError(f"{profile} {kind} publication failed — {reason}") from None
                    message = f"{profile} {kind} miss — {reason}. Build this input from source."
                    print("::notice::" + message)
                print("- " + message, file=summary)

    hits = results["hit"]
    if publish:
        status = "published" if results["published"] else "unchanged"
    else:
        status = "hit" if hits == kinds else "partial" if hits else "miss"
    if hits and parser != "disabled":
        with Path(os.environ["GITHUB_ENV"]).open("a", encoding="utf-8") as stream:
            print("CREXX_QA_DSL_REVISION=" + parser, file=stream)
    outputs = {"status": status, "hits": " ".join(hits), "path": directory.as_posix() if hits else "",
               "published": " ".join(results["published"]), "unchanged": " ".join(results["unchanged"]),
               "parser": parser, "digests": json.dumps(digests, separators=(",", ":"))}
    with Path(os.environ["GITHUB_OUTPUT"]).open("a", encoding="utf-8") as stream:
        for key, value in outputs.items():
            print(f"{key}={value}", file=stream)


if __name__ == "__main__":
    try:
        main()
    except (ExchangeError, OSError, subprocess.TimeoutExpired) as error:
        raise SystemExit(str(error) if isinstance(error, ExchangeError) else type(error).__name__)
