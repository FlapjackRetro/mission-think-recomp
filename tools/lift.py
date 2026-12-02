"""Check the retail inputs and generate Mission's eight private C chunks (called by CMake)."""
import hashlib
import importlib.metadata
from pathlib import Path
import re
import struct
import subprocess
import sys

RETAIL_SHA256 = "5e6a08f7306e70d7fb9298bceed854382bcbae052548312d3375ef61791b52d1"
BRANCH = re.compile(r"^(\s*)(?:if \(.*\) )?goto L_([0-9A-F]{8}); /\* 0x([0-9A-F]{8}):")


def check(exe, checkout, pin, git):
    if hashlib.sha256(exe.read_bytes()).hexdigest() != RETAIL_SHA256:
        sys.exit(f"{exe} must be the original version 1.0 executable (SHA-256 {RETAIL_SHA256})")
    revision = subprocess.check_output([git, "-C", checkout, "rev-parse", "HEAD"], text=True).strip()
    if revision != pin:
        sys.exit(f"Expected pcrecomp {pin}, found {revision}")
    if importlib.metadata.version("capstone") != "5.0.9":
        sys.exit("Install the pinned lifter dependency: python -m pip install capstone==5.0.9")


def borland_code_symbols(image, code_base):
    """Named C++ functions in the retail FB0A debug directory, relative to CODE."""
    signature, length = struct.unpack_from("<4sI", image, len(image) - 8)
    base = len(image) - length
    if signature != b"FB0A" or image[base:base + 4] != signature:
        raise ValueError("Missing retail Borland symbols")
    directory = base + struct.unpack_from("<I", image, base + 4)[0]
    header_size, entry_size, count = struct.unpack_from("<HHI", image, directory)
    streams = {}
    for i in range(count):
        kind, _, offset, size = struct.unpack_from("<HHII", image, directory + header_size + i * entry_size)
        streams[kind] = image[base + offset:base + offset + size]

    names = [b""]  # Borland name indices start at one.
    data = streams[0x0130]
    pos = 4
    for _ in range(struct.unpack_from("<I", data)[0]):
        end = data.index(0, pos + 1)
        names.append(data[pos + 1:end])
        pos = end + 1

    publics = streams[0x0129]
    pos = 32
    while pos < len(publics):
        size, kind = struct.unpack_from("<HH", publics, pos)
        if size == 26 and kind == 0x0020:
            name, _, offset, section = struct.unpack_from("<4I", publics, pos + 12)
            # Type descriptors also live in CODE. Only callable names carry
            # the Borland function signature after the method or function name.
            if section == 1 and not names[name].startswith(b"@$xt$") and re.search(rb"\$x?q", names[name]):
                yield code_base + offset
        pos += size + 2


def generate(exe, checkout, gen):
    sys.path.insert(0, str(checkout / "tools" / "lift"))
    from translator import Disassembler, discover_functions, generate_recomp_files, load_pe

    info, image, imports = load_pe(exe)
    functions = discover_functions(image, info, imports)
    # Borland type records contain apparent CALL opcodes in embedded names.
    # Neither record has a code reference; decoding them produces calls outside the PE.
    for address in (0x004897CD, 0x004A6928):
        functions.pop(address, None)
    # Function pointers used by array initializers, resource lookups and
    # idle callbacks can start immediately after inline type information.
    decoder = Disassembler(image, info.image_base, info.sections)
    for address in sorted(set(borland_code_symbols(image, info.code_start)) - functions.keys()):
        func = decoder.disassemble_function(address, imports)
        if not func or not func.blocks:
            sys.exit(f"Could not decode named function at 0x{address:08X}")
        functions[address] = func
    generate_recomp_files(functions, imports, gen)
    chunks = sorted(gen.glob("recomp_[0-9]*.c"))
    if len(chunks) != 8:
        sys.exit(f"Expected eight chunks for this version, got {len(chunks)}")
    for chunk in chunks:
        lines = chunk.read_text().splitlines(keepends=True)
        for i, line in enumerate(lines):
            if "/* ERROR lifting" in line:
                sys.exit(f"{chunk.name}: {line.strip()}")
            # The native32 host shares one register set. A guest thread spinning
            # without an import must occasionally yield on a backward branch.
            branch = BRANCH.match(line)
            if branch and int(branch[2], 16) <= int(branch[3], 16):
                lines[i] = branch[1] + "RECOMP_BACKEDGE();\n" + line
        chunk.write_text("".join(lines))


if __name__ == "__main__":
    mode, original, repo, *args = sys.argv[1:]
    if mode == "check":
        check(Path(original), Path(repo), *args)
    elif mode == "generate":
        generate(Path(original), Path(repo), Path(args[0]))
    else:
        sys.exit(f"Unknown lift operation: {mode}")
