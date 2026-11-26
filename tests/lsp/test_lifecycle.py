"""Lifecycle and document-sync behaviour of `cx lsp`."""
from lspclient import LspClient


def test_initialize_advertises_the_documented_capabilities(cx_bin):
    with LspClient(cx_bin) as lsp:
        result = lsp.initialize()
        caps = result["capabilities"]
        assert result["serverInfo"]["name"] == "cx"
        assert caps["textDocumentSync"] == 1  # full sync
        assert caps["definitionProvider"] and caps["declarationProvider"]
        assert caps["hoverProvider"] and caps["documentSymbolProvider"]
        assert caps["documentHighlightProvider"] and caps["referencesProvider"]
        assert caps["renameProvider"]
        assert "." in caps["completionProvider"]["triggerCharacters"]
        assert caps["signatureHelpProvider"]["triggerCharacters"] == ["(", ","]


def test_shutdown_and_exit_end_the_process(cx_bin):
    lsp = LspClient(cx_bin)
    lsp.initialize()
    lsp.shutdown()
    assert lsp.proc.returncode == 0


def test_a_clean_document_publishes_no_diagnostics(open_doc):
    doc = open_doc("navigation.cx")
    assert doc.diagnostics == []


def test_did_change_republishes_diagnostics(lsp, tmp_path):
    path = str(tmp_path / "sync.cx")
    with open(path, "w") as f:
        f.write("int run() { return 0; }\n")
    uri = lsp.open_document(path)
    assert lsp.diagnostics(uri) == []

    lsp.change_document(path, "int run() { return }\n")
    broken = lsp.diagnostics(uri)
    assert len(broken) == 1
    assert broken[0]["severity"] == 1
    assert broken[0]["source"] == "cx"

    lsp.change_document(path, "int run() { return 1; }\n", version=3)
    assert lsp.diagnostics(uri) == []


def test_did_close_clears_diagnostics(lsp, tmp_path):
    path = str(tmp_path / "close.cx")
    with open(path, "w") as f:
        f.write("int run() { return }\n")
    uri = lsp.open_document(path)
    assert lsp.diagnostics(uri)

    lsp.close_document(path)
    params = lsp.wait_notification(
        "textDocument/publishDiagnostics",
        match=lambda p: p.get("uri") == uri,
    )
    assert params["diagnostics"] == []
