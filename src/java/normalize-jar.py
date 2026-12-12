"""Normalize the timestamps of installed launcher JARs."""

import os
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZipInfo


def normalize(path):
    with TemporaryDirectory(dir=path.parent) as directory:
        output = Path(directory) / path.name
        with ZipFile(path) as original, ZipFile(output, "w") as jar:
            for member in original.infolist():
                entry = ZipInfo(member.filename)
                entry.compress_type = member.compress_type
                entry.external_attr = member.external_attr
                jar.writestr(entry, original.read(member))
        output.chmod(path.stat().st_mode & 0o777)
        output.replace(path)


def main(directory, *names):
    destination = Path(directory)
    destdir = os.environ.get("DESTDIR")
    if destdir:
        destination = Path(destdir).joinpath(*destination.parts[1:])
    for name in names:
        normalize(destination / name)


if __name__ == "__main__":
    main(*sys.argv[1:])
