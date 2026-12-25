# cl-exit-code.py N cmd args...: runs cmd, copies its stdout and stderr (in that
# order) to stdout, and fails unless cmd exited with N.
import subprocess
import sys

r = subprocess.run(sys.argv[2:], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
sys.stdout.buffer.write(r.stdout)
sys.stdout.buffer.write(r.stderr)
sys.stdout.flush()
if r.returncode != int(sys.argv[1]):
    sys.exit("exit code %d, expected %s" % (r.returncode, sys.argv[1]))
