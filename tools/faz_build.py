"""Build a standalone Xtensa S3 application ELF without linking firmware."""
import argparse
import os
from pathlib import Path
import subprocess


ROOT = Path(__file__).resolve().parents[1]
SDK = ROOT / "simulator/sdk"
BUNDLED_APPLICATIONS = ("asphalt4", "snakes", "ultramp3")


def resolveSource(name, source=None):
    if not name or name.endswith((".", " ")) or any(character in '<>:"/\\|?*\0' for character in name):
        raise ValueError("Invalid application name")

    if source is not None:
        directory = Path(source)
    elif name == "paint":
        directory = SDK / "examples/paint"
    elif name in BUNDLED_APPLICATIONS:
        directory = SDK / "apps" / name
    else:
        raise ValueError(f"Provide the application directory for {name} with --source.")

    if not directory.is_dir():
        raise FileNotFoundError(f"Application directory not found: {directory}")
    for filename in ("main.cpp", "main.c"):
        entryPoint = directory / filename
        if entryPoint.is_file():
            return entryPoint
    raise FileNotFoundError(f"Expected main.cpp or main.c in {directory}")


def compiler():
    override = os.environ.get("FAZ_XTENSA_CXX")
    if override:
        compilerPath = Path(override)
        if not compilerPath.is_file():
            raise FileNotFoundError(f"FAZ_XTENSA_CXX points to a missing compiler: {compilerPath}")
        return compilerPath

    localApplicationData = os.environ.get("LOCALAPPDATA")
    if localApplicationData:
        toolchains = Path(localApplicationData) / "Arduino15/packages/esp32/tools/esp-x32"
        candidates = sorted(toolchains.glob("*/bin/xtensa-esp32s3-elf-g++.exe"))
        for candidate in reversed(candidates):
            if candidate.is_file():
                return candidate

    raise FileNotFoundError(
        "Install the Arduino ESP32 toolchain or set FAZ_XTENSA_CXX to the full path "
        "of xtensa-esp32s3-elf-g++."
    )


def companionTool(compilerPath, toolName):
    if "g++" not in compilerPath.name:
        raise ValueError("FAZ_XTENSA_CXX must point to the Xtensa g++ compiler.")
    toolPath = compilerPath.with_name(compilerPath.name.replace("g++", toolName))
    if not toolPath.is_file():
        raise FileNotFoundError(f"Missing Xtensa tool: {toolPath}")
    return toolPath


def build(name, source=None):
    entryPoint = resolveSource(name, source)
    sourceDirectory = entryPoint.parent
    compilerPath = compiler()
    stripTool = companionTool(compilerPath, "strip")
    symbolTool = companionTool(compilerPath, "nm")
    outputDirectory = ROOT / "build/faz" / name
    outputDirectory.mkdir(parents=True, exist_ok=True)
    target = outputDirectory / "main.elf"
    compilerFlags = [
        "-Os",
        "-std=c++17",
        "-fPIC",
        "-mlongcalls",
        "-mtext-section-literals",
        "-nostdlib",
        "-nostartfiles",
        "-shared",
        "-fvisibility=hidden",
        "-fdata-sections",
        "-ffunction-sections",
        "-fno-exceptions",
        "-fno-rtti",
        "-fno-threadsafe-statics",
        "-Wl,--gc-sections",
        "-Wl,-e,app_main",
        "-I" + str(SDK / "include"),
        "-I" + str(sourceDirectory),
        "-I" + str(sourceDirectory / "engine"),
    ]
    subprocess.run(
        [str(compilerPath), *compilerFlags, str(entryPoint), "-o", str(target)],
        check=True,
    )
    stripFlags = [
        "--strip-unneeded",
        "--remove-section=.comment",
        "--remove-section=.dynamic",
        "--remove-section=.xt.lit",
        "--remove-section=.xt.prop",
        "--remove-section=.xtensa.info",
    ]
    subprocess.run([str(stripTool), *stripFlags, str(target)], check=True)
    imports = subprocess.check_output(
        [str(symbolTool), "-D", "--undefined-only", str(target)],
        text=True,
    )
    (outputDirectory / "imports.txt").write_text(imports)
    print(imports)
    print(target, target.stat().st_size)
    return target


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", help="paint, asphalt4, snakes, ultramp3 or a custom application name")
    parser.add_argument("--source", type=Path, help="Directory containing main.cpp or main.c")
    arguments = parser.parse_args()
    try:
        build(arguments.app, arguments.source)
    except (OSError, ValueError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
