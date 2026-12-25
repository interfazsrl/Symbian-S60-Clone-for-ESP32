"""Create and verify native Interfaz FAZ packages (stored ZIP, schema 1)."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import zipfile
import zlib


ROOT = Path(__file__).resolve().parents[1]
DIRECTORY_END = struct.Struct("<IHHHHIIH")
LOCAL_HEADER = struct.Struct("<IHHHHHIIIHH")
RESOURCE_ENTRY = struct.Struct("<64sIII")
ICON_SIZE = 44
ICON_PIXELS = ICON_SIZE * ICON_SIZE
RUNTIME = {"name": "native-xtensa-s3-v1", "api": 1, "entry": "code/main.elf"}


def component(value):
    return (
        isinstance(value, str)
        and 0 < len(value) <= 64
        and bool(re.fullmatch(r"[A-Za-z0-9_-][A-Za-z0-9_.-]*", value))
        and not value.endswith(".")
    )


def relative(value):
    if not isinstance(value, str) or not 0 < len(value) <= 180:
        return False

    parts = value.split("/")
    return len(parts) <= 8 and all(component(part) for part in parts)


def elf_ok(image):
    if not 52 <= len(image) <= 1048576 or image[:7] != b"\x7fELF\x01\x01\x01":
        return False

    fileType, machine = struct.unpack_from("<HH", image, 16)
    entryPoint = struct.unpack_from("<I", image, 24)[0]
    return fileType == 3 and machine == 94 and entryPoint != 0


def readDirectory(raw):
    if not DIRECTORY_END.size <= len(raw) <= 33554432:
        raise ValueError("Package size")

    endOffset = len(raw) - DIRECTORY_END.size
    (
        signature,
        diskNumber,
        directoryDisk,
        entriesOnDisk,
        entryCount,
        directorySize,
        directoryOffset,
        commentLength,
    ) = DIRECTORY_END.unpack_from(raw, endOffset)
    if (
        signature != 0x06054B50
        or diskNumber != 0
        or directoryDisk != 0
        or entriesOnDisk != entryCount
        or commentLength != 0
        or not 1 <= entryCount <= 256
        or directorySize + directoryOffset != endOffset
    ):
        raise ValueError("ZIP directory")
    return entryCount, directoryOffset


def checkEntry(info, offset, previousNames):
    fileType = (info.external_attr >> 16) & 0o170000
    if (
        not relative(info.filename)
        or info.compress_type != zipfile.ZIP_STORED
        or info.flag_bits & ~0x800
        or info.extra
        or info.comment
        or info.header_offset != offset
        or info.file_size != info.compress_size
        or fileType == 0o120000
    ):
        raise ValueError("Unsupported ZIP entry")

    name = info.filename.lower()
    for previousName in previousNames:
        if (
            previousName == name
            or previousName.startswith(name + "/")
            or name.startswith(previousName + "/")
        ):
            raise ValueError("Duplicate or overlapping paths")
    previousNames.append(name)


def checkLocalHeader(raw, offset, info):
    (
        signature,
        _version,
        flags,
        compression,
        _time,
        _date,
        checksum,
        storedSize,
        fileSize,
        nameLength,
        extraLength,
    ) = LOCAL_HEADER.unpack_from(raw, offset)
    nameStart = offset + LOCAL_HEADER.size
    nameEnd = nameStart + nameLength
    encodedName = info.filename.encode("utf-8")
    if (
        signature != 0x04034B50
        or flags != info.flag_bits
        or compression != zipfile.ZIP_STORED
        or checksum != info.CRC
        or storedSize != info.file_size
        or fileSize != info.file_size
        or nameLength != len(encodedName)
        or extraLength != 0
        or raw[nameStart:nameEnd] != encodedName
    ):
        raise ValueError("Local ZIP header mismatch")
    return nameEnd + fileSize


def checkEntries(archive, raw, entryCount, directoryOffset):
    entries = archive.infolist()
    if len(entries) != entryCount:
        raise ValueError("Entry count")

    previousNames = []
    offset = 0
    for info in entries:
        checkEntry(info, offset, previousNames)
        offset = checkLocalHeader(raw, offset, info)
        if offset > directoryOffset:
            raise ValueError("Entry bounds")
        # Reading the complete entry also checks its ZIP CRC.
        archive.read(info)

    if offset != directoryOffset or "manifest.json" not in archive.namelist():
        raise ValueError("Manifest or entry gap")


def readManifest(archive):
    if archive.getinfo("manifest.json").file_size > 65536:
        raise ValueError("Manifest limit")

    manifest = json.loads(archive.read("manifest.json"))
    if (
        manifest.get("format") != "interfaz.faz"
        or manifest.get("schema") != 1
        or manifest.get("product") != "esp32-s60"
    ):
        raise ValueError("Format")

    applicationId = manifest.get("id", "")
    version = manifest.get("version")
    if (
        applicationId != applicationId.lower()
        or not component(applicationId)
        or "." not in applicationId
        or not component(version)
        or len(version) > 31
        or not 1 <= len(manifest.get("name", "")) <= 47
        or manifest.get("type") not in ("app", "game")
    ):
        raise ValueError("Identity")

    if manifest.get("runtime") != RUNTIME or manifest.get("screen") != [240, 320]:
        raise ValueError("Runtime")
    return manifest


def checkPayload(archive, manifest, entryCount):
    files = manifest.get("files", [])
    if len(files) != entryCount - 1:
        raise ValueError("Payload list")

    listedPaths = {record["path"] for record in files}
    payloadPaths = set(archive.namelist()) - {"manifest.json"}
    if len(listedPaths) != len(files) or listedPaths != payloadPaths:
        raise ValueError("Payload list")

    for record in files:
        data = archive.read(record["path"])
        if len(data) != record["bytes"] or hashlib.sha256(data).hexdigest() != record["sha256"]:
            raise ValueError("Payload hash")

    if not elf_ok(archive.read("code/main.elf")):
        raise ValueError("Expected S3 dynamic ELF with entry")

    menu = manifest.get("menu", {})
    if menu and (
        menu.get("width") != ICON_SIZE
        or menu.get("height") != ICON_SIZE
        or len(archive.read(menu["icon"])) != ICON_PIXELS * 2
        or len(archive.read(menu["mask"])) != ICON_PIXELS
    ):
        raise ValueError("Icon")


def verify(path):
    raw = Path(path).read_bytes()
    entryCount, directoryOffset = readDirectory(raw)
    with zipfile.ZipFile(path) as archive:
        checkEntries(archive, raw, entryCount, directoryOffset)
        manifest = readManifest(archive)
        checkPayload(archive, manifest, entryCount)
    return manifest


def writeEntry(archive, name, data):
    # Fixed timestamps and permissions keep repeated builds byte-identical.
    info = zipfile.ZipInfo(name, (2026, 11, 19, 0, 0, 0))
    info.compress_type = zipfile.ZIP_STORED
    info.external_attr = 0o100644 << 16
    archive.writestr(info, data)


def create(destination, metadata, files):
    manifest = dict(metadata)
    payload = sorted(files.items())
    manifest["files"] = [
        {"path": name, "bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()}
        for name, data in payload
    ]

    destination = Path(destination)
    destination.parent.mkdir(parents=True, exist_ok=True)
    if destination.exists():
        raise FileExistsError("Release archives are immutable: " + str(destination))

    with zipfile.ZipFile(destination, "w", compression=zipfile.ZIP_STORED) as archive:
        manifestData = (json.dumps(manifest, indent=2) + "\n").encode()
        writeEntry(archive, "manifest.json", manifestData)
        for name, data in payload:
            writeEntry(archive, name, data)

    verify(destination)
    return destination


def addSnakesResources(manifest, files, resources):
    if resources:
        resourceFile = Path(resources)
    else:
        resourceFile = ROOT / "build/snakes-sd/Interfaz/Apps/ro.interfaz.snakes/resources.ifzs"

    pack = resourceFile.read_bytes()
    files["resources.ifzs"] = pack
    resourceCount = struct.unpack_from("<I", pack, 8)[0]
    for index in range(resourceCount):
        entryOffset = 16 + RESOURCE_ENTRY.size * index
        name, offset, size, checksum = RESOURCE_ENTRY.unpack_from(pack, entryOffset)
        if name.split(b"\0")[0] != b"sprite/app-icon":
            continue

        icon = pack[offset:offset + size]
        if (
            zlib.crc32(icon) != checksum
            or struct.unpack_from("<4H", icon) != (ICON_SIZE, ICON_SIZE, 1, 0)
        ):
            raise ValueError("Icon resource")

        maskOffset = 8 + ICON_PIXELS * 2
        files["icons/menu.rgb565"] = icon[8:maskOffset]
        files["icons/menu.a8"] = icon[maskOffset:]
        manifest["menu"] = {
            "icon": "icons/menu.rgb565",
            "mask": "icons/menu.a8",
            "width": ICON_SIZE,
            "height": ICON_SIZE,
        }
        return
    raise ValueError("Original game icon missing")


def example(name, version, output, resources=None):
    if __package__:
        from .faz_build import build
    else:
        from faz_build import build

    files = {"code/main.elf": build(name).read_bytes()}
    if name == "paint":
        applicationId = "ro.interfaz.nativepaint"
        applicationType = "app"
        displayName = "Native Paint"
    else:
        applicationId = "ro.interfaz.snakes"
        applicationType = "game"
        displayName = "Snakes"

    manifest = {
        "format": "interfaz.faz",
        "schema": 1,
        "product": "esp32-s60",
        "id": applicationId,
        "version": version,
        "type": applicationType,
        "name": displayName,
        "runtime": dict(RUNTIME),
        "screen": [240, 320],
    }
    if name == "snakes":
        addSnakesResources(manifest, files, resources)

    path = create(output, manifest, files)
    print(path)
    print(hashlib.sha256(path.read_bytes()).hexdigest())


def packFolder(folder, output):
    manifestPath = folder / "manifest.json"
    manifest = json.loads(manifestPath.read_text(encoding="utf-8"))
    manifest.pop("files", None)
    files = {}
    for path in sorted(folder.rglob("*")):
        if path.is_symlink():
            raise ValueError("Symlinks are not package payload")
        relativePath = path.relative_to(folder).as_posix()
        if path.is_file() and relativePath != "manifest.json":
            files[relativePath] = path.read_bytes()
    return create(output, manifest, files)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="op", required=True)

    verifyParser = commands.add_parser("verify")
    verifyParser.add_argument("path", type=Path)

    packParser = commands.add_parser("pack")
    packParser.add_argument("folder", type=Path)
    packParser.add_argument("--output", type=Path, required=True)

    exampleParser = commands.add_parser("example")
    exampleParser.add_argument("app", choices=["paint", "snakes"])
    exampleParser.add_argument("--version", required=True)
    exampleParser.add_argument("--output", type=Path, required=True)
    exampleParser.add_argument("--resources", type=Path)

    arguments = parser.parse_args()
    if arguments.op == "verify":
        print(json.dumps(verify(arguments.path), indent=2))
    elif arguments.op == "example":
        example(arguments.app, arguments.version, arguments.output, arguments.resources)
    else:
        print(packFolder(arguments.folder, arguments.output))


if __name__ == "__main__":
    main()
