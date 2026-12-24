"""Extract a test ELF and run its Cortex-M7 register model."""
from pathlib import Path
import subprocess
import sys

objcopy, nm, image, script = sys.argv[1:]
binary, symbols = image + ".bin", image + ".nm"
subprocess.run([objcopy, "-O", "binary", image, binary], check=True)
with open(symbols, "wb") as f:
    subprocess.run([nm, "-n", image], stdout=f, check=True)
test = Path(__file__).with_name(script)
subprocess.run([sys.executable, "-B", str(test), binary, symbols], check=True)
