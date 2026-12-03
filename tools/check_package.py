#!/usr/bin/env python3
"""Build isolated native consumers of a source snapshot, tar.gz and relocated install."""

import argparse
import json
import os
import posixpath
import re
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile
from urllib.parse import unquote, urlsplit


ROOT = Path(__file__).resolve().parents[1]
APP = Path("examples/native_consumer")
TOP_FILES = {"CMakeLists.txt", "LICENSE", "library.json", "idf_component.yml", "README.md", "CHANGELOG.md"}
APP_FILES = {"CMakeLists.txt", "main.cpp", "read_temperature.h"}


def inventory(root):
    """The release policy is independent of the packer's inclusion filters."""
    names = TOP_FILES | {(APP / name).as_posix() for name in APP_FILES}
    for path in (root / "include/TMP11x").rglob("*.h"):
        names.add(path.relative_to(root).as_posix())
    for suffix in ("*.h", "*.cpp"):
        names.update(path.relative_to(root).as_posix() for path in (root / "src").glob(suffix))
    notice = (root / "LICENSE").read_text(encoding="utf-8")
    for clause in ("MIT License", "Copyright (c) 2026 THYMOS Solution s.r.o., Jan Havelka",
                   "Permission is hereby granted", "The above copyright notice", 'THE SOFTWARE IS PROVIDED "AS IS"'):
        if clause not in notice:
            raise ValueError(f"LICENSE missing {clause!r}")
    return {name: (root / name).read_bytes() for name in sorted(names)}


def check_packaged_links(contents):
    """Resolve relative Markdown links against files actually present in the archive."""
    for name, data in contents.items():
        if not name.endswith(".md"):
            continue
        prose = re.sub(r"^ *```.*?^ *```[ \t]*$", "", data.decode("utf-8"),
                      flags=re.MULTILINE | re.DOTALL)
        for href in re.findall(r"\[[^\]]*\]\(([^ )]+)\)", prose):
            url = urlsplit(href)
            if url.scheme or url.netloc or not url.path:
                continue
            target = posixpath.normpath(posixpath.join(posixpath.dirname(name), unquote(url.path)))
            if target not in contents and not any(member.startswith(target + "/") for member in contents):
                raise ValueError(f"{name}: link outside the packaged files: {href}")


def pack(root, output, manifest, expected):
    # This portable source archive needs only the Python standard library.
    # An independently packed PlatformIO archive can be supplied with --archive.
    if set(manifest["export"]) != {"include"}:
        raise ValueError("unrecognized manifest export rules; update and test the source packer")
    members = set()
    for pattern in manifest["export"]["include"]:
        if pattern.endswith("/**"):
            pattern += "/*"  # pathlib needs a final file component for recursive patterns.
        members.update(path for path in root.glob(pattern) if path.is_file())
    names = {path.relative_to(root).as_posix() for path in members}
    if names != expected.keys():
        raise ValueError(f"manifest export differs from the release inventory: {sorted(names ^ expected.keys())}")
    with tarfile.open(output, "w:gz") as archive:
        for path in sorted(members):
            archive.add(path, arcname=path.relative_to(root).as_posix(), recursive=False)


def extract_checked(archive_path, destination, expected):
    # Validate raw member names against the exact allowlist. Only write the
    # matched package bytes; filesystem links and tar metadata are never applied.
    contents = {}
    with tarfile.open(archive_path, "r:gz") as archive:
        for member in archive:
            name = member.name
            if name not in expected or name in contents or member.type not in (tarfile.REGTYPE, tarfile.AREGTYPE):
                raise ValueError(f"unexpected, non-regular or duplicate archive member: {name!r}")
            if member.size != len(expected[name]):
                raise ValueError(f"package size differs: {name}")
            contents[name] = archive.extractfile(member).read()
            if contents[name] != expected[name]:
                raise ValueError(f"package bytes differ: {name}")
    if missing := expected.keys() - contents.keys():
        raise ValueError(f"missing archive members: {sorted(missing)}")
    check_packaged_links(contents)
    for name, data in contents.items():
        path = destination / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)


def run(*args, cwd, env=None):
    completed = subprocess.run(list(map(str, args)), cwd=cwd, env=env, check=True,
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=180)
    return completed.stdout.decode(errors="replace").strip()


def guarded_environment(work, cmake, generator):
    """Put native executable sentinels ahead of development tools, including on Windows."""
    project = work / "guard"
    project.mkdir()
    (project / "CMakeLists.txt").write_text(
        "cmake_minimum_required(VERSION 3.16)\nproject(guard LANGUAGES CXX)\n"
        "add_executable(blocked main.cpp)\n", encoding="utf-8")
    (project / "main.cpp").write_text(
        '#include <cstdlib>\n#include <cstdio>\nint main(int, char** argv) {\n'
        '  if (auto* f = std::fopen(std::getenv("TMP11X_TOOL_LOG"), "a")) {\n'
        '    std::fprintf(f, "%s\\n", argv[0]); std::fclose(f);\n  }\n  return 71;\n}\n',
        encoding="utf-8")
    build = project / "build"
    run(cmake, "-S", project, "-B", build, *generator, cwd=work)
    run(cmake, "--build", build, "--config", "Release", cwd=work)
    suffix = ".exe" if os.name == "nt" else ""
    executable, = build.rglob("blocked" + suffix)
    for name in ("git", "python", "python3", "py"):
        shutil.copy2(executable, project / (name + suffix))
    env = os.environ.copy()
    for key in ("IDF_PATH", "CMAKE_PREFIX_PATH", "TMP11x_ROOT", "TMP11x_DIR", "CPLUS_INCLUDE_PATH",
                "CPATH", "LIBRARY_PATH", "CMAKE_TOOLCHAIN_FILE", "CMAKE_PROJECT_INCLUDE_BEFORE"):
        env.pop(key, None)
    env.update(PATH=str(project) + os.pathsep + env["PATH"], TMP11X_TOOL_LOG=str(work / "tool.log"))
    return env


def build_consumer(work, cmake, generator, env, app, build, headers, source, options, version):
    query = build / ".cmake/api/v1/query"
    query.mkdir(parents=True)
    (query / "codemodel-v2").touch()
    run(cmake, "-S", app, "-B", build, *generator, "-DCMAKE_BUILD_TYPE=Release",
        "-DCMAKE_DISABLE_FIND_PACKAGE_Git=ON", "-DCMAKE_DISABLE_FIND_PACKAGE_Python=ON",
        "-DCMAKE_DISABLE_FIND_PACKAGE_Python3=ON", *options, cwd=work, env=env)
    run(cmake, "--build", build, "--config", "Release", "--parallel", "4", cwd=work, env=env)

    reply = build / ".cmake/api/v1/reply"
    model_file, = reply.glob("codemodel-v2-*.json")
    model = json.loads(model_file.read_bytes())
    config = next(c for c in model["configurations"] if c["name"] == "Release")
    targets = {t["name"]: t["jsonFile"] for t in config["targets"]}
    expected = {"tmp11x_native_consumer"}
    if source:
        expected.add("TMP11x")
    # Multi-config generators can also expose CMake utility targets.
    libraries = {}
    for name, file in targets.items():
        target = json.loads((reply / file).read_bytes())
        if target["type"] != "UTILITY":
            libraries[name] = target
    if libraries.keys() != expected:
        raise ValueError(f"unexpected consumer targets: {sorted(libraries)}")
    for name, target in libraries.items():
        includes = {Path(entry["path"]).resolve() for group in target["compileGroups"]
                    for entry in group.get("includes", [])}
        if includes != {headers.resolve()}:
            raise ValueError(f"{name} include directories: {includes}")
        units = {(app / item["path"]).resolve() for item in target["sources"] if "compileGroupIndex" in item}
        wanted = set((source / "src").glob("*.cpp")) if name == "TMP11x" else {app / "main.cpp"}
        if units != wanted:
            raise ValueError(f"{name} compiled outside its package: {units ^ wanted}")
    filename = "tmp11x_native_consumer" + (".exe" if os.name == "nt" else "")
    executable, = (build / item["path"] for item in libraries["tmp11x_native_consumer"]["artifacts"]
                   if Path(item["path"]).name == filename)
    if run(executable, cwd=work, env=env) != version:
        raise ValueError("consumer output differs from library.json version")


def check_install(prefix, expected):
    license_path = "share/licenses/TMP11x/LICENSE"
    config_path = "lib/cmake/TMP11x/TMP11xConfig"
    installed = {path.relative_to(prefix).as_posix() for path in prefix.rglob("*") if path.is_file()}
    headers = {name for name in expected if name.startswith("include/")}
    metadata = {license_path, config_path + ".cmake", config_path + "-release.cmake",
                config_path + "Version.cmake"}
    archives = installed - headers - metadata
    if archives not in ({"lib/libTMP11x.a"}, {"lib/TMP11x.lib"}):
        raise ValueError(f"unexpected installed files or missing static library: {sorted(archives)}")
    if installed != headers | metadata | archives:
        raise ValueError(f"incomplete install: {sorted((headers | metadata) - installed)}")
    for path in headers | {license_path}:
        original = "LICENSE" if path == license_path else path
        if (prefix / path).read_bytes() != expected[original]:
            raise ValueError(f"installed contents differ: {path}")


def qualify(work, archive_path, generator):
    cmake = shutil.which("cmake")
    if not cmake:
        raise ValueError("cmake is required")
    generator = ["-G", generator] if generator else []
    run(sys.executable, "-B", ROOT / "tools/check_version_sync.py", cwd=work)
    expected = inventory(ROOT)
    manifest = json.loads(expected["library.json"])
    if manifest["license"] != "MIT" or manifest.get("dependencies"):
        raise ValueError("expected an MIT core with no package dependencies")
    if archive_path is None:
        archive_path = work / "TMP11x.tar.gz"
        pack(ROOT, archive_path, manifest, expected)
    source = work / "source"
    for name in expected:
        destination = source / name
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT / name, destination)
    extracted = work / "unpacked"
    extract_checked(archive_path, extracted, expected)
    env = guarded_environment(work, cmake, generator)
    version = manifest["version"]
    prefix = work / "install"
    for package in (source, extracted):
        build = work / (package.name + "-build")
        app = work / (package.name + "-app")
        shutil.copytree(package / APP, app)
        build_consumer(work, cmake, generator, env, app, build, package / "include", package,
                       [f"-DTMP11X_SOURCE_DIR={package}", f"-DCMAKE_INSTALL_PREFIX={prefix}",
                        "-DCMAKE_INSTALL_LIBDIR=lib", "-DCMAKE_INSTALL_INCLUDEDIR=include",
                        "-DCMAKE_INSTALL_DATADIR=share"], version)
        if package == extracted:
            run(cmake, "--install", build, "--config", "Release", cwd=work, env=env)
        shutil.rmtree(package)
        shutil.rmtree(build)
    moved = work / "moved prefix"
    prefix.rename(moved)
    check_install(moved, expected)
    for config in (moved / "lib/cmake/TMP11x").glob("*.cmake"):
        content = config.read_text(encoding="utf-8").replace("\\", "/").casefold()
        if any(path.as_posix().casefold() in content for path in (ROOT, work)):
            raise ValueError(f"{config.name} embeds a source/build path")
    search = [f"-DCMAKE_FIND_ROOT_PATH={moved}", "-DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=ONLY",
              "-DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF", "-DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF",
              f"-DCMAKE_PREFIX_PATH={moved}"]
    build_consumer(work, cmake, generator, env, app, work / "installed-build", moved / "include", None,
                   ["-DTMP11X_USE_INSTALLED=ON", *search], version)

    # Inspect the exact-version import in its own project so the sample must
    # discover the installed target using its shipped CMakeLists.txt.
    probe = work / "import"
    probe.mkdir()
    (probe / "CMakeLists.txt").write_text(
        "cmake_minimum_required(VERSION 3.16)\nproject(import_probe LANGUAGES CXX)\n"
        f"find_package(TMP11x {version} EXACT CONFIG REQUIRED)\n"
        "get_target_property(deps TMP11x::TMP11x INTERFACE_LINK_LIBRARIES)\n"
        "if(deps)\n  message(FATAL_ERROR \"Unexpected exported dependencies: ${deps}\")\nendif()\n",
        encoding="utf-8")
    run(cmake, "-S", probe, "-B", work / "import-build", *generator, *search, cwd=work, env=env)
    if (work / "tool.log").exists():
        raise ValueError(f"consumer invoked Git/Python: {(work / 'tool.log').read_text()}")
    print(f"PASS: {len(expected)} byte-matched files; source, extracted and relocated consumers ran {version}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path, help="qualify an independently packed .tar.gz from this source")
    parser.add_argument("--generator", default=os.environ.get("CMAKE_GENERATOR") or
                        ("MinGW Makefiles" if os.name == "nt" and shutil.which("mingw32-make") else None))
    args = parser.parse_args()
    base = ROOT / "build/package"
    base.mkdir(parents=True, exist_ok=True)
    try:
        with tempfile.TemporaryDirectory(dir=base, prefix="check-") as scratch:
            qualify(Path(scratch), args.archive, args.generator)
    except subprocess.CalledProcessError as error:
        print(error.stdout.decode(errors="replace"), file=sys.stderr)
        print(error, file=sys.stderr)
        return 1
    except (OSError, ValueError, tarfile.TarError, subprocess.TimeoutExpired) as error:
        print(error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
