"""Check first-party firmware readability without an Arduino toolchain."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
AREAS = ("firmware/S60Simulator", "loader", "keyboard/KeyboardTest",
         "sdk/include", "sdk/examples/paint", "sdk/apps")
EXTENSIONS = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".ino", ".inl", ".ipp", ".tpp"}
EXCLUDED = {"generated", "vendor", "build"}

# Keep physical line numbers and inspect macro bodies, including continuations.
NON_CODE = re.compile(
    r'//(?:\\\n|[^\n])*|/\*[\s\S]*?\*/'
    r'|(?:u8|[LuU])?R"([^\s()\\]{0,16})\([\s\S]*?\)\1"'
    r'''|(?:u8|[LuU])?(?:"(?:\\[\s\S]|[^"\\])*"|'(?:\\[\s\S]|[^'\\])*')'''
    r"|\b\d[\w.']*"
    r'|^[ \t]*#\s*(?:include\b[^\n]*|define\s+\w+(?:\([^)\n]*\))?|\w+)', re.M)
SHORTCUT = re.compile(r"\+\+|--|(?:<<|>>|[-+*/%&|^])=|\?")
FUNCTION = re.compile(
    r"\b(?!if\b|for\b|while\b|switch\b|catch\b|constexpr\b)\w+\s*\((?:[^(){};]|\([^()]*\))*\)"
    r"\s*(?:(?:const|override|final|noexcept)\s*)*(?:->[^{};]+)?\{.*\}")
# Limit pointer and reference matches to likely types to avoid arithmetic expressions.
TYPE = r"(?:auto|bool|char|short|int|long|unsigned|signed|float|double|void|\w+_t|[A-Z]\w*)"
DECLARATION = re.compile(
    rf"\b(?:{TYPE}(?:<[^;<>{{}}]+>)?\s*(?:\(\s*)?[*&]+\s*"
    r"|(?!(?:return|case|goto|namespace|class|struct|enum|typename|using)\b)[A-Za-z_]\w*(?:<[^;<>{}]+>)?\s+)"
    r"(?:\w+(?:\s*\[[^\]]*\])?\s*(?:=[^();,{}]*)?,\s*[*&\s]*)*?"
    r"(?:\w+::)*([A-Za-z])\b(?=\s*[=,;:()\[\]{}])")


def violations(source):
    code = NON_CODE.sub(lambda match: " " + "\n" * match[0].count("\n"), source)
    for line_number, line in enumerate(code.splitlines(), 1):
        for match in SHORTCUT.finditer(line):
            yield line_number, f"shortcut operator {match[0]}"
        if FUNCTION.search(line):
            yield line_number, "single-line function"
    for match in DECLARATION.finditer(code):
        yield code.count("\n", 0, match.start(1)) + 1, f"single-letter name {match[1]}"


class FirmwareReadability(unittest.TestCase):
    def test_firmware_sources(self):
        for area in AREAS:
            directory = ROOT / "simulator" / area
            paths = [path for path in directory.rglob("*")
                     if path.suffix.lower() in EXTENSIONS and path.name != "logo.h"
                     and not EXCLUDED.intersection(path.relative_to(directory).parts)
                     and path.is_file()]
            self.assertTrue(paths, f"No sources found in {area}")
            for path in sorted(paths):
                with self.subTest(source=path.relative_to(ROOT).as_posix()):
                    errors = [f"line {number}: {reason}"
                              for number, reason in violations(path.read_text(encoding="utf-8"))]
                    if errors:
                        self.fail("\n".join(errors))


if __name__ == "__main__":
    unittest.main()
