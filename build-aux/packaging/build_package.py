#!/usr/bin/env python3
"""Build a native package from the current Meson installation plan."""

import argparse
import json
import os
from pathlib import Path
import plistlib
import re
import shutil
import subprocess
import tempfile


APP_ID = "org.gnome.gitlab.msduman.MeshMC"


def output(*command):
    return subprocess.check_output(command, text=True).strip()


def run(*command):
    subprocess.run(command, check=True)


def pkg_path(package, variable):
    return Path(output("pkg-config", f"--variable={variable}", package))


def install_tree(build, stage):
    options = {option["name"]: option["value"] for option in
               json.loads(output("meson", "introspect", "--buildoptions", build))}
    run("meson", "install", "-C", build, "--no-rebuild", "--destdir", stage)

    def installed(key):
        absolute = Path(options["prefix"]) / options[key]
        return stage.joinpath(*absolute.parts[1:])

    return installed("bindir"), installed("datadir"), installed("localedir")


def runtime_data(share, lib, sdk_share):
    """Copy GTK data and write a relocatable version of its pixbuf cache."""
    for theme in ("Adwaita", "hicolor"):
        source = sdk_share / "icons" / theme
        if source.is_dir():
            shutil.copytree(source, share / "icons" / theme, dirs_exist_ok=True,
                            ignore=shutil.ignore_patterns("icon-theme.cache"))
        elif theme == "Adwaita":
            raise ValueError(f"Install the Adwaita icon theme under {sdk_share}")

    schema_source = sdk_share / "glib-2.0" / "schemas"
    schemas = share / "glib-2.0" / "schemas"
    schemas.mkdir(parents=True, exist_ok=True)
    for schema in schema_source.glob("org.gtk*.gschema.xml"):
        shutil.copy2(schema, schemas)
    if not list(schemas.glob("*.xml")):
        raise ValueError(f"GTK schemas are missing from {schema_source}")
    run("glib-compile-schemas", schemas)

    module_dir = pkg_path("gdk-pixbuf-2.0", "gdk_pixbuf_moduledir")
    cache_file = pkg_path("gdk-pixbuf-2.0", "gdk_pixbuf_cache_file")
    if not cache_file.is_file():
        cache_file = module_dir.parent / "loaders.cache"
    cache = cache_file.read_text(encoding="utf-8")
    modules = []
    cache_lines = []
    for line in cache.splitlines():
        if line.startswith("#"):
            continue
        if re.fullmatch(r'"[^"]+\.(?:so|dylib|dll)"', line, flags=re.I):
            name = line[1:-1].replace("\\", "/").rsplit("/", 1)[-1]
            source = module_dir / name
            destination = lib / "pixbuf" / name
            destination.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, destination)
            modules.append((source, destination))
            line = f'"@MESH_LIB@/pixbuf/{name}"'
        cache_lines.append(line)
    if not any("svg" in source.name for source, _ in modules):
        raise ValueError("The gdk-pixbuf SVG loader is missing from the GTK runtime")
    (share / "meshmc" / "loaders.cache.in").write_text("\n".join(cache_lines) + "\n", encoding="utf-8")

    gio_source = pkg_path("gio-2.0", "giomoduledir")
    tls_modules = list(gio_source.glob("*gnutls.*"))
    if not tls_modules:
        gio_source = sdk_share.parent / "lib" / "gio" / "modules"
        tls_modules = list(gio_source.glob("*gnutls.*"))
    gio_directory = lib / "gio" / "modules"
    gio_directory.mkdir(parents=True, exist_ok=True)
    if not tls_modules:
        raise ValueError(f"Install glib-networking with GnuTLS support in {gio_source}")
    for source in tls_modules:
        destination = gio_directory / source.name
        shutil.copy2(source, destination)
        modules.append((source, destination))
    return modules


def package_macho(executable, frameworks, modules):
    libraries = {}
    to_scan = [(executable, executable), *modules]
    scanned = []
    for source, destination in to_scan:
        names = [line.strip().split(" (compatibility version", 1)[0]
                 for line in output("otool", "-L", source).splitlines()[1:]]
        identities = output("otool", "-D", source).splitlines()[1:]
        commands = output("otool", "-l", source)
        rpaths = re.findall(r"cmd LC_RPATH\s+cmdsize \d+\s+path (.*?) \(offset \d+\)", commands)
        edits = []
        for name in names:
            if name in identities or name.startswith(("/usr/lib/", "/System/Library/")):
                continue
            if name.startswith("@loader_path/"):
                dependency = source.parent / name.removeprefix("@loader_path/")
            elif name.startswith("@executable_path/"):
                dependency = executable.parent / name.removeprefix("@executable_path/")
            elif name.startswith("@rpath/"):
                relative = name.removeprefix("@rpath/")
                search = [Path(path.replace("@loader_path", str(source.parent))
                               .replace("@executable_path", str(executable.parent))) for path in rpaths]
                search.extend((source.parent, pkg_path("gio-2.0", "libdir")))
                dependency = next((path / relative for path in search if (path / relative).is_file()), Path(name))
            else:
                dependency = Path(name)
            if not dependency.is_absolute() or not dependency.is_file():
                raise ValueError(f"Cannot resolve {name} needed by {source}")
            filename = dependency.name
            if filename in libraries:
                if libraries[filename].resolve() != dependency.resolve():
                    raise ValueError(f"Different dependencies share the name {filename}")
            else:
                libraries[filename] = dependency
                target = frameworks / filename
                shutil.copy2(dependency, target)
                to_scan.append((dependency, target))
            relative = os.path.relpath(frameworks / filename, destination.parent)
            edits.extend(("-change", name, f"@loader_path/{relative}"))
        if identities:
            edits.extend(("-id", f"@rpath/{destination.name}"))
        for path in dict.fromkeys(rpaths):
            edits.extend(("-delete_rpath", path))
        if edits:
            destination.chmod(destination.stat().st_mode | 0o200)
            run("install_name_tool", *edits, destination)
        scanned.append(destination)

    for binary in reversed(scanned[1:]):
        run("codesign", "--force", "--sign", "-", binary)


def macos(source, version, binaries, data, locales, work):
    app = work / "MeshMC.app"
    contents = app / "Contents"
    framework = contents / "Frameworks"
    framework.mkdir(parents=True)
    main = contents / "MacOS" / "meshmc"
    main.parent.mkdir()
    shutil.copy2(binaries / "meshmc", main)
    share = contents / "Resources" / "share"
    shutil.copytree(data, share)
    shutil.copytree(locales, share / "locale", dirs_exist_ok=True)
    shutil.copy2(source / "data" / "branding" / "MeshMC.icns", contents / "Resources")
    prefix = Path(output("brew", "--prefix"))
    shutil.copy2(prefix / "etc" / "ca-certificates" / "cert.pem", share / "meshmc" / "ca-bundle.pem")
    plist = {
        "CFBundleDevelopmentRegion": "en",
        "CFBundleDisplayName": "MeshMC",
        "CFBundleExecutable": "meshmc",
        "CFBundleIconFile": "MeshMC.icns",
        "CFBundleIdentifier": APP_ID,
        "CFBundleInfoDictionaryVersion": "6.0",
        "CFBundleName": "MeshMC",
        "CFBundlePackageType": "APPL",
        "CFBundleShortVersionString": version,
        "CFBundleVersion": version,
        "NSHighResolutionCapable": True,
        "CFBundleURLTypes": [{"CFBundleURLName": APP_ID, "CFBundleURLSchemes": ["meshmc"]}],
        "CFBundleDocumentTypes": [{
            "CFBundleTypeName": "Minecraft Modrinth Pack",
            "CFBundleTypeExtensions": ["mrpack"],
            "CFBundleTypeRole": "Viewer",
        }],
    }
    with (contents / "Info.plist").open("wb") as file:
        plistlib.dump(plist, file)
    modules = runtime_data(share, framework, prefix / "share")
    package_macho(main, framework, modules)
    run("codesign", "--force", "--sign", "-", app)
    run("codesign", "--verify", "--deep", "--strict", app)
    return app


def package_dlls(executable, modules):
    sdk_bin = pkg_path("gtk4", "prefix") / "bin"
    system_bin = Path(os.environ["SystemRoot"]) / "System32"
    scanner = shutil.which("objdump") or shutil.which("llvm-objdump")
    if not scanner:
        raise ValueError("Install objdump from the GTK build toolchain")
    available = {dll.name.lower(): dll for dll in sdk_bin.glob("*.dll")}
    known = set()
    to_scan = [executable, *(destination for _, destination in modules)]
    for binary in to_scan:
        for name in re.findall(r"DLL Name:\s*(\S+)", output(scanner, "-p", binary)):
            key = name.lower()
            if key in known:
                continue
            known.add(key)
            if key in available:
                target = executable.parent / name
                shutil.copy2(available[key], target)
                to_scan.append(target)
            elif not key.startswith(("api-ms-win-", "ext-ms-win-")) and not (system_bin / name).is_file():
                raise ValueError(f"Cannot resolve {name} needed by {binary}")


def windows(source, version, binaries, data, locales, work):
    app = work / "payload"
    executable = app / "bin" / "meshmc.exe"
    executable.parent.mkdir(parents=True)
    shutil.copy2(binaries / "meshmc.exe", executable)
    shutil.copy2(source / "data" / "branding" / "MeshMC.ico", app / "MeshMC.ico")
    share = app / "share"
    shutil.copytree(data, share)
    shutil.copytree(locales, share / "locale", dirs_exist_ok=True)
    modules = runtime_data(share, app / "lib", pkg_path("gtk4", "prefix") / "share")
    package_dlls(executable, modules)

    setup = work / "MeshMC-Setup.exe"
    compiler = shutil.which("makensis") or shutil.which("makensis.exe")
    if not compiler:
        raise ValueError("Install NSIS and add makensis to PATH")
    template = (source / "build-aux" / "packaging" / "windows.nsi").read_text(encoding="utf-8")
    script = work / "windows.nsi"
    script.write_text(template.replace("@VERSION@", version), encoding="utf-8")
    subprocess.run((compiler, script.name), cwd=work, check=True)
    return setup


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("platform", choices=("macos", "windows"))
    parser.add_argument("version")
    args = parser.parse_args()
    build = Path(os.environ["MESON_BUILD_ROOT"])
    source = Path(os.environ["MESON_SOURCE_ROOT"])
    packages = build / "packages"
    packages.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".package-", dir=packages) as temporary:
        work = Path(temporary)
        binaries, data, locales = install_tree(build, work / "stage")
        packager = macos if args.platform == "macos" else windows
        result = packager(source, args.version, binaries, data, locales, work)
        destination = packages / result.name
        if destination.is_dir():
            shutil.rmtree(destination)
        result.replace(destination)
        print(destination)


if __name__ == "__main__":
    main()
