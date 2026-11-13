#!/usr/bin/env python3
"""Run clang-tidy on app translation units, caching successful results."""

import argparse
import concurrent.futures
import hashlib
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile


def digest_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def fingerprint(paths):
    try:
        return {str(path): digest_file(path) for path in sorted(set(paths))}
    except OSError:
        return None


def dependencies(entry):
    # GCC and Clang emit a make dependency list, including system headers. On
    # other toolchains a failed dependency scan disables caching for that unit.
    if os.name == "nt":
        return None
    args = entry.get("arguments") or shlex.split(entry["command"])
    filtered = []
    skip = False
    for arg in args:
        if skip:
            skip = False
        elif arg == "-o":
            skip = True
        elif arg != "-c":
            filtered.append(arg)
    try:
        result = subprocess.run(filtered + ["-M", "-MT", "lint-target"],
                                cwd=entry["directory"], capture_output=True, text=True)
        if result.returncode:
            return None
        deps = result.stdout.replace("\\\n", " ").partition(":")[2]
        if not deps:
            return None
        return [str((Path(entry["directory"]) / p).resolve()) for p in shlex.split(deps)]
    except (OSError, ValueError):
        return None


def compiler_identity(entry):
    args = entry.get("arguments") or shlex.split(entry["command"], posix=os.name != "nt")
    compiler = shutil.which(args[0])
    if not compiler or Path(compiler).stem in {"ccache", "sccache", "distcc"}:
        return None
    try:
        version = subprocess.run([compiler, "--version"], capture_output=True, text=True,
                                 check=True).stdout
        components = {str(Path(compiler).resolve()): digest_file(compiler)}
        if os.name != "nt":
            probe = subprocess.run([compiler, "-print-prog-name=cc1plus"],
                                   capture_output=True, text=True)
            component = probe.stdout.strip()
            component_path = (shutil.which(component) or component) if component else ""
            if component_path and Path(component_path).is_file():
                components[str(Path(component_path).resolve())] = digest_file(component_path)
        return {"version": version, "components": components}
    except (OSError, subprocess.SubprocessError):
        return None


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--source-dir", required=True)
    parser.add_argument("--build-dir", required=True)
    parser.add_argument("--full", action="store_true")
    parser.add_argument("--sources", nargs="+", required=True)
    args = parser.parse_args()
    root = Path(args.source_dir).resolve()
    build = Path(args.build_dir).resolve()
    tidy = shutil.which("clang-tidy")
    if not tidy:
        print("clang-tidy was not found", file=sys.stderr)
        return 1
    try:
        database = json.loads((build / "compile_commands.json").read_text(encoding="utf-8"))
        sources = {str((root / source).resolve()) for source in args.sources if source.endswith(".cpp")}
        entries = {}
        for item in database:
            source = str((Path(item["directory"]) / item["file"]).resolve())
            output = item.get("output", "").replace("\\", "/")
            command = item.get("command", " ".join(item.get("arguments", [])))
            marker = "CMakeFiles/rdr2-mod-manager.dir/"
            if source in sources and marker in (output or command.replace("\\", "/")):
                if source in entries:
                    raise ValueError(f"Multiple application compile commands for {source}")
                entries[source] = item
        if set(entries) != sources:
            raise ValueError("Missing application compile commands: " + ", ".join(sorted(sources - set(entries))))
        analysis = build / "clang-tidy"
        analysis.mkdir(parents=True, exist_ok=True)
        cleaned = []
        for item in entries.values():
            item = item.copy()
            if "command" in item:
                item["command"] = item["command"].replace(" -mno-direct-extern-access", "")
            if "arguments" in item:
                item["arguments"] = [arg for arg in item["arguments"] if arg != "-mno-direct-extern-access"]
            cleaned.append(item)
        (analysis / "compile_commands.json").write_text(json.dumps(cleaned, indent=2), encoding="utf-8")
        version = subprocess.run([tidy, "--version"], capture_output=True, text=True, check=True).stdout
        tidy_path = Path(tidy).resolve()
        tool_id = [str(tidy_path), digest_file(tidy_path), version]
        compiler_ids = {}
        for entry in entries.values():
            command_args = entry.get("arguments") or shlex.split(entry["command"], posix=os.name != "nt")
            compiler = command_args[0]
            if compiler not in compiler_ids:
                compiler_ids[compiler] = compiler_identity(entry)
        configs = [root / ".clang-tidy"] + list((root / "src").rglob(".clang-tidy"))
        configs = [str(p) for p in configs if p.is_file()]
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        print(f"Could not prepare C++ lint: {error}", file=sys.stderr)
        return 1

    def run(item):
        source, entry = item
        key = hashlib.sha256(source.encode()).hexdigest()
        cache = analysis / (key + ".json")
        command_args = entry.get("arguments") or shlex.split(entry["command"], posix=os.name != "nt")
        compiler_id = compiler_ids[command_args[0]]
        environment = {key: os.environ.get(key) for key in (
            "PATH", "CPATH", "CPLUS_INCLUDE_PATH", "C_INCLUDE_PATH", "SDKROOT",
            "MACOSX_DEPLOYMENT_TARGET", "INCLUDE", "CLANG_CONFIG_FILE", "GCC_EXEC_PREFIX",
            "COMPILER_PATH", "LIBRARY_PATH")}
        identity = {"command": entry, "tool": tool_id, "compiler": compiler_id,
                    "environment": environment, "runner": digest_file(__file__),
                    "configs": fingerprint(configs)}
        try:
            previous = json.loads(cache.read_text(encoding="utf-8")) if not args.full else {}
        except (OSError, ValueError):
            previous = {}
        deps = dependencies(entry)
        paths = sorted(set((deps or []) + [source] + configs))
        if compiler_id and deps and previous.get("identity") == identity and previous.get("files"):
            if set(paths) == set(previous["files"]) and fingerprint(paths) == previous["files"]:
                return source, True, True, ""
        before = fingerprint(paths) if deps and compiler_id else None
        try:
            result = subprocess.run([tidy, "-p", str(analysis), source], cwd=root,
                                    capture_output=True, text=True)
        except OSError as error:
            return source, False, False, str(error)
        output = result.stdout + result.stderr
        if result.returncode == 0 and before is not None and before == fingerprint(paths):
            data = {"identity": identity, "files": before}
            with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=analysis,
                                             delete=False) as temporary:
                json.dump(data, temporary)
                temp_path = temporary.name
            os.replace(temp_path, cache)
        else:
            cache.unlink(missing_ok=True)
        return source, result.returncode == 0, False, output

    workers = min(4, os.cpu_count() or 1)
    failures = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as pool:
        for source, success, cached, output in pool.map(run, sorted(entries.items())):
            label = os.path.relpath(source, root)
            print(f"{'cached' if cached else 'checked' if success else 'FAILED'}: {label}", flush=True)
            if output and not cached:
                print(output, end="" if output.endswith("\n") else "\n", flush=True)
            failures += not success
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
