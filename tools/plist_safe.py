"""Bounded registry plist parsing; no entity resolution or format-blind scans."""
import plistlib
import struct
from xml.sax import SAXParseException

from defusedxml.common import DefusedXmlException
from defusedxml.expatreader import DefusedExpatParser

MAX_BYTES = 16 * 1024 * 1024
MAX_DEPTH = 128
MAX_NODES = 1_000_000
# Conservative estimate for decoded object and container storage, not a RSS guarantee.
MAX_DECODED_BYTES = 64 * 1024 * 1024


def _invalid(*_args):
    raise plistlib.InvalidFileException("unsupported plist declaration or structure")


class _UniqueKeys(dict):
    """Reject ambiguous dictionary keys before they overwrite prior values."""

    def __setitem__(self, key, value):
        if not isinstance(key, str) or key in self:
            raise plistlib.InvalidFileException("invalid or duplicate plist key")
        super().__setitem__(key, value)


class _PlistReader(DefusedExpatParser):
    # defusedxml 0.7.1 installs its security handlers in reset(), not __init__.
    # The SAX lexical DTD callback omits has_internal_subset. Retain the
    # underlying four-argument callback at this version-pinned boundary.
    def reset(self):
        super().reset()
        parser = self._parser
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
        # Preserve defusedxml entity/external handlers. Expat's documented
        # XML_PARAM_ENTITY_PARSING_NEVER value is zero: never fetch the DTD.
        parser.SetParamEntityParsing(0)


def _xml_preflight(raw):
    reader = _PlistReader(forbid_dtd=False, forbid_entities=True, forbid_external=True)
    reader.feed(raw)
    reader.close()


def _binary_preflight(raw):
    if len(raw) < 40:
        _invalid()
    offsets, refs, count, top, table = struct.unpack('>6xBBQQQ', raw[-32:])
    if (not 1 <= offsets <= 8 or not 1 <= refs <= 8 or
            not 0 < count <= MAX_NODES or top >= count or
            not 8 <= table <= len(raw)-32 or
            count*offsets > len(raw)-32-table):
        _invalid()
    # CPython caches by object ID, not offset. Distinct IDs must never
    # alias or overlap the same serialized payload. Shared references to
    # one ID remain valid. Bound decoded work before plistlib allocates.
    starts = sorted(int.from_bytes(raw[p:p+offsets], 'big')
                    for p in range(table, table + count*offsets, offsets))
    budget = MAX_DECODED_BYTES - count * 128
    if budget < 0:
        _invalid()
    for index, start in enumerate(starts):
        end = starts[index+1] if index+1 < count else table
        if not 8 <= start < end <= table:
            _invalid()
        token = raw[start]
        kind, small = token >> 4, token & 15
        cursor = start + 1
        size = small
        if kind in (4, 5, 6, 10, 13) and small == 15:
            if cursor >= end or raw[cursor] >> 4 != 1 or raw[cursor] & 15 > 3:
                _invalid()
            width = 1 << (raw[cursor] & 15)
            cursor += 1
            if width > end-cursor:
                _invalid()
            size = int.from_bytes(raw[cursor:cursor+width], 'big')
            cursor += width
        if token in (0, 8, 9, 15):
            span = cost = 0
        elif kind == 1 and small <= 4:
            span = cost = 1 << small
        elif token in (0x22, 0x23, 0x33):
            span = cost = 4 if token == 0x22 else 8
        elif kind == 8 and small <= 7:
            span = cost = small + 1
        elif kind in (4, 5, 6):
            span = size * (2 if kind == 6 else 1)
            cost = size * (1 if kind == 4 else 4)
        elif kind in (10, 13):
            span = size * refs * (2 if kind == 13 else 1)
            cost = size * (128 if kind == 13 else 16)
        else:
            _invalid()
        if span > end-cursor or cost > budget:
            _invalid()
        budget -= cost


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
        return _bounded_graph(plistlib.loads(raw, dict_type=_UniqueKeys))
    except (SAXParseException, DefusedXmlException, RecursionError, OverflowError,
            struct.error, AttributeError, ValueError):
        raise plistlib.InvalidFileException("malformed or excessive plist") from None
