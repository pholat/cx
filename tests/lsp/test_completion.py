"""Completion: receiver typing, promise/machine contracts and the general list.

Each case file leaves the receiver at the cursor (`list.`) or places the cursor
inside a member (`o.q.|m`); the two shapes exercise the receiver-type recovery
in `doc/lsp.md` § *Receiver-type recovery on incomplete code*.
"""


def test_the_general_list_offers_symbols_and_keywords(open_doc):
    doc = open_doc("navigation.cx")
    labels = set(doc.labels("general"))
    assert {"work", "make_work", "twice"} <= labels
    assert {"int", "return", "struct"} <= labels


def test_a_promise_receiver_lists_the_coroutine_contract(open_doc):
    doc = open_doc("promise_members.cx")
    assert set(doc.labels("promise")) == {"resume", "cancel", "status", "result"}


def test_a_promise_payload_chain_offers_the_struct_fields(open_doc):
    doc = open_doc("promise_payload.cx")
    # The list is prefix-filtered by the member the cursor sits in, so the two
    # hops of the chain are checked separately rather than as one unfiltered
    # list: `a.result.` types as the payload struct, not as the promise.
    assert set(doc.labels("payload")) == {"a"}
    assert set(doc.labels("payload_b")) == {"b"}


def test_a_struct_receiver_offers_fields_and_trait_vtable_pointers(open_doc):
    doc = open_doc("struct_members.cx")
    items = {i["label"]: i.get("detail") for i in doc.completion_items("members")}
    assert items == {"n": "int", "Iterable": "trait vtable"}


def test_a_trait_vtable_pointer_offers_the_required_methods(open_doc):
    doc = open_doc("trait_vtable.cx")
    assert set(doc.labels("methods")) == {"len", "at"}


def test_a_chained_receiver_is_typed_hop_by_hop(open_doc):
    doc = open_doc("nested_chain.cx")
    arrow = {i["label"]: i.get("detail") for i in doc.completion_items("arrow")}
    chain = {i["label"]: i.get("detail") for i in doc.completion_items("chain")}
    # `o.p` is an `inner *` and `o.q` an `inner`, so both offer `inner`'s fields;
    # the typed prefix (`n` / `m`) narrows the list to one.
    assert arrow == {"n": "int"}
    assert chain == {"m": "int"}


def test_a_receiver_inside_a_namespace_offers_namespaced_methods(open_doc):
    doc = open_doc("namespace_members.cx")
    assert doc.labels("method") == ["get"]
    assert doc.labels("arrow_method") == ["get"]


def test_a_state_machine_receiver_offers_the_generated_api(open_doc):
    doc = open_doc("sm_receiver.cx")
    items = {i["label"]: i.get("detail") for i in doc.completion_items("api")}
    assert set(items) == {
        "init",
        "reset",
        "get_state",
        "process_event",
        "state",
        "ctx",
        "action_on_start",
    }
