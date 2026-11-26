#!/usr/bin/env python3
"""Query definition/hover/completion at every identifier in every `.cx` file and
write one deterministic line per (file, position, method, result).

    lspsweep.py [cx] [out.txt] [dir]

Defaults: `cx` is the repo's `./cx`, `out.txt` is stdout, `dir` is
`tests/golden`. Output lines are `<file>|<line>:<char>:<method>|<json result>`,
so two runs (before/after a change) diff cleanly:

    .venv/bin/python tests/lsp/helpers/lspsweep.py ./cx /tmp/before.txt
    ...                                                 ./cx /tmp/after.txt
    diff -u /tmp/before.txt /tmp/after.txt

Every position that touches an identifier char is queried (both definition and
hover), plus one completion at the end of each identifier. Use the pytest suite
(`make lsp-test`) for assertions; this script is for eyeballing a whole corpus.
"""
import glob
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))


def frame(obj):
    body = json.dumps(obj).encode()
    return b"Content-Length: %d\r\n\r\n" % len(body) + body


def positions(text):
    out = []
    for li, line in enumerate(text.split("\n")):
        ident = lambda c: c.isalnum() or c == '_'
        for ci, ch in enumerate(line):
            if ident(ch) and (ci == 0 or not ident(line[ci-1])):
                for k in range(ci, len(line)):
                    if not ident(line[k]):
                        break
                    out.append((li, k, "definition"))
                    out.append((li, k, "hover"))
                out.append((li, k, "completion"))
    return out


def run(cx, path):
    text = open(path).read()
    uri = "file://" + os.path.abspath(path)
    reqs = positions(text)
    msgs = [
        {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {}},
        {"jsonrpc": "2.0", "method": "textDocument/didOpen",
         "params": {"textDocument": {"uri": uri, "languageId": "cx",
                                     "version": 1, "text": text}}},
    ]
    for i, (l, c, m) in enumerate(reqs):
        msgs.append({"jsonrpc": "2.0", "id": 100 + i,
                     "method": "textDocument/" + m,
                     "params": {"textDocument": {"uri": uri},
                                "position": {"line": l, "character": c}}})
    msgs.append({"jsonrpc": "2.0", "id": 9999, "method": "shutdown", "params": {}})
    msgs.append({"jsonrpc": "2.0", "method": "exit", "params": {}})
    p = subprocess.Popen([cx, "lsp"], stdin=subprocess.PIPE,
                         stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    out, _ = p.communicate(b"".join(frame(m) for m in msgs), timeout=600)
    i = 0
    res = {}
    while i < len(out):
        j = out.find(b"\r\n\r\n", i)
        if j < 0:
            break
        hdr = out[i:j].decode()
        n = int([h for h in hdr.split("\r\n")
                 if h.lower().startswith("content-length")][0].split(":")[1])
        obj = json.loads(out[j+4:j+4+n])
        i = j + 4 + n
        rid = obj.get("id")
        if isinstance(rid, int) and rid >= 100:
            k = rid - 100
            if k < len(reqs):
                l, c, m = reqs[k]
                res["%d:%d:%s" % (l, c, m)] = obj.get("result")
    return res


def main():
    cx = sys.argv[1] if len(sys.argv) > 1 else os.path.join(REPO_ROOT, "cx")
    out = open(sys.argv[2], "w") if len(sys.argv) > 2 else sys.stdout
    directory = (sys.argv[3] if len(sys.argv) > 3
                 else os.path.join(REPO_ROOT, "tests", "golden"))
    files = sorted(glob.glob(os.path.join(directory, "*.cx")))
    for f in files:
        if f.endswith(".fail.cx"):
            continue
        r = run(cx, f)
        for k in sorted(r):
            out.write("%s|%s|%s\n" % (os.path.basename(f), k,
                                      json.dumps(r[k], sort_keys=True)))
    if out is not sys.stdout:
        out.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
