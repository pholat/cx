"""Navigation: definition/declaration, hover, signature help, symbols, rename."""


def test_definition_of_a_call_names_the_callee_declaration(open_doc):
    doc = open_doc("navigation.cx")
    decl_line = doc.line_of("int twice(int v)")
    loc = doc.definition("call")
    assert loc["uri"] == doc.uri
    span = loc["range"]
    assert span["start"]["line"] == decl_line
    # the returned span is the declaration, so it contains the name's line
    assert span["start"]["line"] <= decl_line <= span["end"]["line"]


def test_declaration_resolves_like_definition(open_doc):
    doc = open_doc("navigation.cx")
    definition = doc.definition("call")
    declaration = doc.request("textDocument/declaration", "call")
    assert declaration == definition


def test_hover_on_a_call_shows_the_signature(open_doc):
    doc = open_doc("navigation.cx")
    assert doc.hover("call") == "int twice(int v)"


def test_hover_on_the_final_hop_of_a_chain_shows_the_payload_field(open_doc):
    doc = open_doc("navigation.cx")
    assert doc.hover("field") == "int a"


def test_definition_on_a_chained_field_names_the_field_declarator(open_doc):
    doc = open_doc("navigation.cx")
    loc = doc.definition("field")
    assert loc["uri"] == doc.uri
    field_line = doc.line_of("    int a;")  # inside `struct work`
    assert loc["range"]["start"]["line"] == field_line
    assert loc["range"]["start"]["character"] == 8


def test_signature_help_names_the_parameters(open_doc):
    doc = open_doc("navigation.cx")
    result = doc.request("textDocument/signatureHelp", "args")
    assert result["activeParameter"] == 0
    signature = result["signatures"][result["activeSignature"]]
    assert signature["label"] == "int twice(int v)"
    assert [p["label"] for p in signature["parameters"]] == ["int v"]


def test_highlight_references_and_rename_cover_the_declaration_and_the_call(
    open_doc,
):
    doc = open_doc("navigation.cx")
    call_line = doc.pos("call")[0]
    decl_line = doc.line_of("int twice(int v)")
    expected_lines = {decl_line, call_line}

    highlight = doc.request("textDocument/documentHighlight", "call")
    assert {h["range"]["start"]["line"] for h in highlight} == expected_lines

    references = doc.request(
        "textDocument/references", "call", context={"includeDeclaration": True}
    )
    assert {r["range"]["start"]["line"] for r in references} == expected_lines
    assert {r["uri"] for r in references} == {doc.uri}

    edit = doc.request("textDocument/rename", "call", newName="twice2")
    assert list(edit["changes"]) == [doc.uri]
    edits = edit["changes"][doc.uri]
    assert {e["range"]["start"]["line"] for e in edits} == expected_lines
    assert {e["newText"] for e in edits} == {"twice2"}


def test_document_symbols_include_the_top_level_declarations(open_doc):
    doc = open_doc("navigation.cx")
    symbols = doc.client.request(
        "textDocument/documentSymbol", {"textDocument": {"uri": doc.uri}}
    )
    by_name = {s["name"]: s for s in symbols}
    assert {"work", "make_work", "twice", "run"} <= set(by_name)
    assert {c["name"] for c in by_name["work"]["children"]} == {"a", "b"}
