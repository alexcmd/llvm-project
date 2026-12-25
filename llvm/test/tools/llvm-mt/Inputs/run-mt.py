# Runs the command of the arguments; prints its exit code and the bytes of its
# standard output, a line for each one of them, without the current directory.
import os
import subprocess
import sys

p = subprocess.run(sys.argv[1:], stdout=subprocess.PIPE)
print("exit", p.returncode)
text = p.stdout.decode().replace("\\\\?\\", "").replace(os.getcwd() + os.sep, "<D>")
for line in text.split("\n"):
    print("[" + line.replace("\r", "<CR>") + "]")
