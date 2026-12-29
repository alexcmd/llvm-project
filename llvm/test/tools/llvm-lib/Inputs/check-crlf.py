# Checks the line ends of a tool's text output: at least <min lines> lines, each
# ending in CRLF, no other CR.
#   check-crlf.py <file or - for stdin> <min lines>
import sys

name, least = sys.argv[1], int(sys.argv[2])
data = sys.stdin.buffer.read() if name == "-" else open(name, "rb").read()
crlf = data.count(b"\r\n")
if (
    crlf < least
    or not data.endswith(b"\r\n")
    or data.count(b"\n") != crlf
    or data.count(b"\r") != crlf
):
    sys.exit(
        "bad line ends: %d CRLF, %d LF, %d CR\n%r"
        % (crlf, data.count(b"\n"), data.count(b"\r"), data[:2000])
    )
