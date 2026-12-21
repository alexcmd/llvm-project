# exit-code.py N -- cmd args...: runs cmd, copies its stdout and stderr (in
# that order) to stdout, then fails unless cmd exited with N. link.exe exits
# with the message number (LNK1218 under /WX: the warning's number; LNK1147:
# 1147); POSIX keeps only the low 8 bits of a status, so there N & 0xff is
# compared.
import subprocess
import sys

expected = int(sys.argv[1])
assert sys.argv[2] == "--"
r = subprocess.run(sys.argv[3:], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
sys.stdout.buffer.write(r.stdout)
sys.stdout.buffer.write(r.stderr)
sys.stdout.flush()
want = expected if sys.platform == "win32" else expected & 0xFF
if r.returncode != want:
    sys.stderr.write("exit code %d, expected %d\n" % (r.returncode, want))
    sys.exit(1)
