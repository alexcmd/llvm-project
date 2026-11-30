# Runs a tool (the first argument) for each of the scripts and prints the exit
# code and the codes of the messages.
import re
import subprocess
import sys

for script in sys.argv[2:]:
    p = subprocess.run(
        [sys.argv[1], "/fo", "each.res", script], stdout=subprocess.PIPE
    )
    codes = re.findall(rb"(?:error|warning) (RC\d+)", p.stdout)
    print(script, p.returncode, b" ".join(codes).decode())
