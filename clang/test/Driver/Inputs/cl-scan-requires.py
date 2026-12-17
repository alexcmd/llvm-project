"""Prints the "requires" of a cl /scanDependencies file on one line.

A named module is its name; a header unit its header in the quotes or brackets of
the lookup method, then =<source path> without the directory part if the path is
absolute.
"""
import json
import ntpath
import sys

names = []
for r in json.load(sys.stdin)["rules"][0]["requires"]:
    name = r["logical-name"]
    if "source-path" in r:
        path = r["source-path"]
        if "/" in path or "\\" in path:
            path = "*\\" + ntpath.basename(path)
        form = "<%s>" if r["lookup-method"] == "include-angle" else '"%s"'
        name = form % name + "=" + path
    names.append(name)
print("requires:", " ".join(names) or "nothing")
