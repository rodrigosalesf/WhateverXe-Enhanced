"""Bounded registry plist parsing; no entity resolution or format-blind scans."""
import plistlib
import struct
from xml.parsers import expat

MAX_BYTES = 16 * 1024 * 1024
MAX_DEPTH = 128
MAX_NODES = 1_000_000


def _invalid(*_args):
    raise plistlib.InvalidFileException("unsupported plist declaration or structure")


def _xml_preflight(raw):
    # Use parser events, not a substring scan: comments, CDATA and binary data
    # containing XML-looking bytes are not entity declarations.
    parser = expat.ParserCreate()
    depth = nodes = 0

    def begin(_name, _attrs):
        nonlocal depth, nodes
        depth += 1
        nodes += 1
        if depth > MAX_DEPTH or nodes > MAX_NODES:
            _invalid()

    def end(_name):
        nonlocal depth
        depth -= 1

    def doctype(name, system, public, internal):
        apple = ("http://www.apple.com/DTDs/PropertyList-1.0.dtd",
                 "https://www.apple.com/DTDs/PropertyList-1.0.dtd")
        if (name != "plist" or internal or
                (system is not None and (system not in apple or
                 public != "-//Apple//DTD PLIST 1.0//EN")) or
                (system is None and public is not None)):
            _invalid()

    parser.StartElementHandler = begin
    parser.EndElementHandler = end
    parser.StartDoctypeDeclHandler = doctype
    parser.EntityDeclHandler = _invalid
    parser.ExternalEntityRefHandler = _invalid
    parser.SetParamEntityParsing(expat.XML_PARAM_ENTITY_PARSING_NEVER)
    parser.Parse(raw, True)


def _binary_preflight(raw):
    if len(raw) < 40:
        _invalid()
    offsets, refs, count, top, table = struct.unpack('>6xBBQQQ', raw[-32:])
    if (not 1 <= offsets <= 8 or not 1 <= refs <= 8 or
            not 0 < count <= MAX_NODES or top >= count or
            not 8 <= table <= len(raw)-32 or
            count*offsets > len(raw)-32-table):
        _invalid()
    # Every declared object must start within the object region, not the
    # header, offset table, or trailer. This is not full reference validation.
    for position in range(table, table + count*offsets, offsets):
        offset = int.from_bytes(raw[position:position+offsets], 'big')
        if not 8 <= offset < table:
            _invalid()


def _bounded_graph(root):
    # Binary plists may contain repeated or cyclic references. Bound visited
    # edges and reject cycles even when the input object table is small.
    active = set()
    stack = [(iter((root,)), None)]
    seen = 0
    while stack:
        try:
            value = next(stack[-1][0])
        except StopIteration:
            _, identity = stack.pop()
            if identity is not None:
                active.remove(identity)
            continue
        seen += 1
        if seen > MAX_NODES:
            _invalid()
        if isinstance(value, (dict, list, tuple)):
            identity = id(value)
            if identity in active or len(stack) > MAX_DEPTH:
                _invalid()
            active.add(identity)
            stack.append((iter(value.values() if isinstance(value, dict) else value), identity))
    return root


def loads(raw):
    if not isinstance(raw, bytes) or not raw or len(raw) > MAX_BYTES:
        raise plistlib.InvalidFileException("invalid plist input size or type")
    try:
        if raw.startswith(b"bplist00"):
            _binary_preflight(raw)
        else:
            _xml_preflight(raw)
        return _bounded_graph(plistlib.loads(raw))
    except (expat.ExpatError, RecursionError, OverflowError, struct.error) as exc:
        raise plistlib.InvalidFileException("malformed or excessive plist") from exc
