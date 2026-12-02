"""Run the staged host and verify evidence from inside the compiled guest functions."""
from pathlib import Path
import subprocess
import sys
import tempfile


def main(host):
    # The host changes into its game directory. Give the child an absolute
    # trace path in a fresh directory to rule out a previous successful run.
    with tempfile.TemporaryDirectory(dir=Path.cwd()) as tmp:
        trace = Path(tmp) / "entries.txt"
        result = subprocess.run([host, "--verify-capacity", "--calltrace", trace],
                                capture_output=True, text=True, timeout=20)
        print(result.stderr, end="")
        if result.returncode or not trace.exists():
            sys.exit(f"Startup failed with process status 0x{result.returncode & 0xffffffff:08X}")
        entries = [line.split()[1] for line in trace.read_text().splitlines()]
    if not entries or entries[0] != "00401000" or entries[-1] != "0041D170":
        sys.exit("Expected a trace through the retail memory and disk checks")
    milestones = iter(entries)
    for address in ("00489572", "004AE287", "0041D140", "0041D21A"):
        if address not in milestones:
            sys.exit(f"Missing startup milestone 0x{address}")
    if "unresolved VA" in result.stderr:
        sys.exit("Startup missed a lifted callback")
    print(f"Verified {len(entries)} translated calls through the memory and disk checks.")


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())
