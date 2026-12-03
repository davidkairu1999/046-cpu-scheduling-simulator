"""Capture the actual executable's synthetic scheduling comparison."""
import subprocess
import tempfile
from test_integration import BINARY

with tempfile.TemporaryDirectory(prefix="p100-scheduling-demo-") as directory:
    result = subprocess.run([str(BINARY), "--demo"], cwd=directory,
                            capture_output=True, text=True, timeout=5)
    print("$ sched-sim --demo")
    print(result.stdout, end="")
    if result.stderr:
        print(result.stderr, end="")
    print(f"exit status: {result.returncode}")
    if result.returncode:
        raise SystemExit(result.returncode)
