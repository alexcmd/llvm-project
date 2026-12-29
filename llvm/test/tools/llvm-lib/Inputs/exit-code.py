import subprocess
import sys

# exit-code.py <code> <command...>: checks the exit code and that nothing is
# written to stderr. Prints stdout.
r = subprocess.run(sys.argv[2:], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
sys.stdout.buffer.write(r.stdout)
sys.stdout.flush()
want = int(sys.argv[1])
if sys.platform != "win32":
    want &= 0xFF
if r.returncode != want or r.stderr:
    sys.exit("exit code %d, stderr %r" % (r.returncode, r.stderr))
