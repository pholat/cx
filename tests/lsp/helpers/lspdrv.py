#!/usr/bin/env python3
"""Drive `cx lsp` over stdio with a didOpen + a list of requests.

    lspdrv.py <file.cx> <position>:<method> [...]

`<method>` is the LSP method suffix (`definition`, `hover`, `completion`,
`declaration`, `signatureHelp`, ...). `<position>` is either 0-based
`<line>:<char>` or — for a file in `tests/lsp/cases/` — the name of a
`<<|name|>>` marker (the markers are stripped before the text is sent, exactly
as the pytest suite does). Every response is printed as one JSON object per
line, in request order.

    lspdrv.py tests/lsp/cases/navigation.cx call:definition call:hover
    lspdrv.py tests/lsp/sources/nested_struct_access.cx 13:17:hover 14:16:hover

For asserting rather than eyeballing, use the pytest suite (`make lsp-test`).
"""
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
CX = os.environ.get("CX", os.path.join(REPO_ROOT, "cx"))

sys.path.insert(0, os.path.dirname(HERE))
from lspclient import read_case  # noqa: E402  (needs the sys.path insert)


def frame(obj):
    body = json.dumps(obj).encode()
    return b"Content-Length: %d\r\n\r\n" % len(body) + body


def parse_requests(args, cursors):
    reqs = []
    for a in args:
        pos, method = a.rsplit(":", 1)
        if ":" in pos:
            line, char = pos.split(":")
            reqs.append((int(line), int(char), method))
        elif pos in cursors:
            line, char = cursors[pos]
            reqs.append((line, char, method))
        else:
            raise SystemExit(
                "unknown position %r (markers: %s)" % (pos, sorted(cursors))
            )
    return reqs


def main():
    if len(sys.argv) < 2:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    path = sys.argv[1]
    text, cursors = read_case(path)
    uri = "file://" + os.path.abspath(path)
    reqs = parse_requests(sys.argv[2:], cursors)

    p = subprocess.Popen([CX, "lsp"], stdin=subprocess.PIPE,
                         stdout=subprocess.PIPE, stderr=None)
    msgs = [
        {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {}},
        {"jsonrpc": "2.0", "method": "initialized", "params": {}},
        {"jsonrpc": "2.0", "method": "textDocument/didOpen",
         "params": {"textDocument": {"uri": uri, "languageId": "cx",
                                     "version": 1, "text": text}}},
    ]
    rid = 2
    for (l, c, m) in reqs:
        msgs.append({"jsonrpc": "2.0", "id": rid, "method":
                     "textDocument/" + m,
                     "params": {"textDocument": {"uri": uri},
                                "position": {"line": l, "character": c}}})
        rid += 1
    msgs.append({"jsonrpc": "2.0", "id": rid, "method": "shutdown", "params": {}})
    msgs.append({"jsonrpc": "2.0", "method": "exit", "params": {}})
    data = b"".join(frame(m) for m in msgs)
    out, _ = p.communicate(data, timeout=30)

    # parse responses
    i = 0
    while i < len(out):
        j = out.find(b"\r\n\r\n", i)
        if j < 0:
            break
        hdr = out[i:j].decode()
        n = int([h for h in hdr.split("\r\n") if h.lower().startswith("content-length")][0].split(":")[1])
        body = out[j+4:j+4+n]
        i = j + 4 + n
        obj = json.loads(body)
        if "id" in obj and obj["id"] != 1:
            print(json.dumps(obj, indent=None))
    return 0


if __name__ == "__main__":
    sys.exit(main())
