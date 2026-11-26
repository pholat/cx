"""Minimal JSON-RPC 2.0 client for driving `cx lsp` from pytest.

`cx lsp` speaks LSP over stdio with `Content-Length` framing. This module owns
only the transport + lifecycle so a test can talk in documents, positions and
requests:

    with LspClient(cx_bin) as lsp:
        lsp.initialize()
        doc = open_case(lsp, "tests/lsp/cases/promise_members.cx")
        assert "result" in doc.labels("promise")

A background thread parses frames, so a request never has to reason about the
`publishDiagnostics` notifications the server sends on `didOpen` / `didChange`:
they are queued and picked up by `diagnostics()` (messages a request walks past
are re-queued, never dropped).

`read_case` / `path_to_uri` keep the tests free of framing and locating
boilerplate; `Document` wraps an open case file with its marker positions.
"""
import json
import os
import queue
import re
import subprocess
import tempfile
import threading
import time

DEFAULT_TIMEOUT = 120.0

# A cursor marker in a case file: `<<|name|>>` (or `<<||>>` for an unnamed one,
# which is then called `cursor`). The marker is removed from the document text
# the server sees; its offset becomes the completion/definition position.
MARKER_RE = re.compile(r"<<\|([A-Za-z0-9_]*)\|>>")


class LspError(RuntimeError):
    """The server answered a request with a JSON-RPC `error` member."""

    def __init__(self, method, error):
        self.method = method
        self.error = error
        super().__init__("%s failed: %s" % (method, json.dumps(error)))


class LspTimeout(RuntimeError):
    pass


def path_to_uri(path):
    """`file://` + absolute path. Deliberately not `realpath`: the server joins
    import targets onto the URI it was given, so both sides must agree on the
    same (unresolved) spelling."""
    return "file://" + os.path.abspath(path)


def read_case(path):
    """Read a `.cx` case file and split it into (text, cursors).

    Every `<<|name|>>` marker is removed and recorded as a 0-based
    (line, character) position under `name` (`cursor` when unnamed).
    """
    source = open(path, encoding="utf-8").read()
    lines, cursors = [], {}
    line, col = 0, 0
    buf = []
    i = 0
    while i < len(source):
        m = MARKER_RE.match(source, i)
        if m:
            cursors[m.group(1) or "cursor"] = (line, col)
            i = m.end()
            continue
        ch = source[i]
        buf.append(ch)
        i += 1
        if ch == "\n":
            lines.append("".join(buf))
            buf = []
            line, col = line + 1, 0
        else:
            col += 1
    if buf:
        lines.append("".join(buf))
    return "".join(lines), cursors


class Document:
    """A case file opened in a client, with its marker positions resolved.

    `<<|name|>>` markers in the file become `cursors[name]` = (line, char),
    0-based, and are removed from `text` — so a test reads

        doc = open_case(lsp, "tests/lsp/cases/promise_members.cx")
        assert "result" in doc.labels("promise")
    """

    def __init__(self, client, path, text, cursors, diagnostics):
        self.client = client
        self.path = path
        self.uri = path_to_uri(path)
        self.text = text
        self.cursors = cursors
        self.diagnostics = diagnostics

    @property
    def lines(self):
        return self.text.split("\n")

    def pos(self, name="cursor"):
        try:
            return self.cursors[name]
        except KeyError:
            raise AssertionError(
                "%s has no `<<|%s|>>` marker (markers: %s)"
                % (self.path, name, sorted(self.cursors))
            ) from None

    def line_of(self, fragment):
        """0-based index of the first line containing `fragment`."""
        for i, line in enumerate(self.lines):
            if fragment in line:
                return i
        raise AssertionError("%r does not appear in %s" % (fragment, self.path))

    def completion_items(self, name="cursor"):
        return self.client.completions(self.uri, *self.pos(name))

    def labels(self, name="cursor"):
        return [item.get("label") for item in self.completion_items(name)]

    def hover(self, name="cursor"):
        result = self.client.hover(self.uri, *self.pos(name))
        return result["contents"]["value"] if result else None

    def definition(self, name="cursor"):
        return self.client.definition(self.uri, *self.pos(name))

    def request(self, method, name="cursor", **extra):
        params = self.client.position_params(self.uri, *self.pos(name))
        params.update(extra)
        return self.client.request(method, params)


def open_case(client, path, wait_diagnostics=True):
    """Read `path` (resolving `<<|name|>>` markers), open it, collect its
    diagnostics, and return a `Document`."""
    text, cursors = read_case(path)
    uri = client.open_document(path, text)
    diagnostics = client.diagnostics(uri) if wait_diagnostics else None
    return Document(client, path, text, cursors, diagnostics)


class LspClient:
    def __init__(self, cx, timeout=DEFAULT_TIMEOUT):
        self._timeout = timeout
        self._id = 0
        self._queue = queue.Queue()
        self._pending = []
        self._stderr = tempfile.TemporaryFile()
        self._closed = False
        self.proc = subprocess.Popen(
            [cx, "lsp"],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=self._stderr,
        )
        self._reader = threading.Thread(target=self._read_loop, daemon=True)
        self._reader.start()

    # ------------------------------------------------------------ transport
    def _read_loop(self):
        out = self.proc.stdout
        while True:
            headers = {}
            while True:
                line = out.readline()
                if not line:
                    self._queue.put(None)
                    return
                line = line.decode("utf-8", "replace").strip()
                if not line:
                    break
                if ":" in line:
                    k, v = line.split(":", 1)
                    headers[k.strip().lower()] = v.strip()
            try:
                n = int(headers["content-length"])
            except (KeyError, ValueError):
                self._queue.put(None)
                return
            body = out.read(n)
            if body is None or len(body) < n:
                self._queue.put(None)
                return
            self._queue.put(json.loads(body.decode("utf-8")))

    def _send(self, message):
        body = json.dumps(message).encode("utf-8")
        frame = b"Content-Length: %d\r\n\r\n" % len(body) + body
        self.proc.stdin.write(frame)
        self.proc.stdin.flush()

    def _stderr_text(self):
        try:
            self._stderr.flush()
            self._stderr.seek(0)
            return self._stderr.read().decode("utf-8", "replace")
        except (OSError, ValueError):
            return ""

    def _next_raw(self, deadline):
        """Next frame from the server, ignoring stashed notifications."""
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            raise LspTimeout("no message within %.1fs" % self._timeout)
        try:
            msg = self._queue.get(timeout=remaining)
        except queue.Empty:
            raise LspTimeout("no message within %.1fs" % self._timeout) from None
        if msg is None:
            raise LspTimeout(
                "the server closed the connection (stderr: %r)"
                % self._stderr_text()
            )
        return msg

    def _next_message(self, deadline):
        """Pending notifications first (a `request` stashes them), then the
        socket. Only `request` / `wait_notification` use this; `request` reads
        `_next_raw` so a stashed message cannot be picked up twice."""
        if self._pending:
            return self._pending.pop(0)
        return self._next_raw(deadline)

    # --------------------------------------------------------------- public
    @property
    def timeout(self):
        return self._timeout

    def notify(self, method, params=None):
        msg = {"jsonrpc": "2.0", "method": method}
        if params is not None:
            msg["params"] = params
        self._send(msg)

    def request(self, method, params=None, timeout=None):
        self._id += 1
        rid = self._id
        msg = {"jsonrpc": "2.0", "id": rid, "method": method}
        if params is not None:
            msg["params"] = params
        self._send(msg)
        deadline = time.monotonic() + (timeout or self._timeout)
        while True:
            reply = self._next_raw(deadline)
            if reply.get("id") == rid and (
                "result" in reply or "error" in reply
            ):
                if "error" in reply:
                    raise LspError(method, reply["error"])
                return reply.get("result")
            self._pending.append(reply)

    def wait_notification(self, method, match=None, timeout=None):
        """Wait for a notification named `method`; `match(params)` filters.

        Messages that do not match are put back on the pending list, so a later
        `diagnostics` call still sees them.
        """
        deadline = time.monotonic() + (timeout or self._timeout)
        scanned = []
        try:
            while True:
                if self._pending:
                    msg = self._pending.pop(0)
                else:
                    msg = self._next_raw(deadline)
                if msg.get("method") == method and (
                    match is None or match(msg.get("params") or {})
                ):
                    return msg["params"]
                scanned.append(msg)
        finally:
            self._pending = scanned + self._pending

    # ------------------------------------------------------------ lifecycle
    def initialize(self, params=None):
        result = self.request(
            "initialize",
            params or {"processId": None, "rootUri": None, "capabilities": {}},
        )
        self.notify("initialized", {})
        return result

    def shutdown(self):
        if self._closed:
            return
        self._closed = True
        try:
            self.request("shutdown", None)
            self.notify("exit", None)
            self.proc.wait(timeout=self._timeout)
        finally:
            if self.proc.poll() is None:
                self.proc.kill()
                self.proc.wait()

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.shutdown()

    # ------------------------------------------------------------ documents
    def open_document(self, path, text=None, version=1):
        text = text if text is not None else open(path, encoding="utf-8").read()
        self.notify(
            "textDocument/didOpen",
            {
                "textDocument": {
                    "uri": path_to_uri(path),
                    "languageId": "cx",
                    "version": version,
                    "text": text,
                }
            },
        )
        return path_to_uri(path)

    def change_document(self, path, text, version=2):
        self.notify(
            "textDocument/didChange",
            {
                "textDocument": {"uri": path_to_uri(path), "version": version},
                "contentChanges": [{"text": text}],
            },
        )

    def close_document(self, path):
        self.notify(
            "textDocument/didClose",
            {"textDocument": {"uri": path_to_uri(path)}},
        )

    # -------------------------------------------------------------- queries
    @staticmethod
    def position_params(uri, line, char):
        return {
            "textDocument": {"uri": uri},
            "position": {"line": line, "character": char},
        }

    def completions(self, uri, line, char):
        result = self.request(
            "textDocument/completion", self.position_params(uri, line, char)
        )
        # LSP allows a bare array or a CompletionList; cx returns the array.
        items = result.get("items", []) if isinstance(result, dict) else result
        return items or []

    def hover(self, uri, line, char):
        return self.request(
            "textDocument/hover", self.position_params(uri, line, char)
        )

    def definition(self, uri, line, char):
        return self.request(
            "textDocument/definition", self.position_params(uri, line, char)
        )

    def diagnostics(self, uri, timeout=None):
        """The diagnostics published for `uri` by the last change to it."""
        params = self.wait_notification(
            "textDocument/publishDiagnostics",
            match=lambda p: p.get("uri") == uri,
            timeout=timeout,
        )
        return params.get("diagnostics", [])
