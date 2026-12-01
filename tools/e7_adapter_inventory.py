"""Static selected literal inventory; not method or ABI qualification."""
import re
from e7_macho_sections import section_bytes

TARGETS = ('__cstring', '__objc_methname', '__objc_classname')
PATTERN = re.compile(r'archive|dynamic.?librar|compiler|llvm|bitcode|descriptor|shared.?cache|posh|indirectcommand|meshshader|air.v[0-9]', re.I)
MAX_SECTION = 1024 * 1024
MAX_STRING = 512
MAX_MATCHES = 512


def inventory(data):
    result = {}
    for key, raw in section_bytes(data, TARGETS).items():
        if len(raw) > MAX_SECTION:
            raise ValueError('literal section exceeds audit budget')
        matches = set()
        # Ignore unterminated trailing bytes and non-printable strings.
        for token in raw.split(b'\0')[:-1]:
            if not 0 < len(token) <= MAX_STRING or not all(32 <= byte <= 126 for byte in token):
                continue
            value = token.decode('ascii')
            if PATTERN.search(value):
                matches.add(value)
                if len(matches) > MAX_MATCHES:
                    raise ValueError('literal inventory exceeds audit budget')
        result[key.split(',', 1)[1]] = sorted(matches)
    return result


def compare_inventory(left, right):
    return {key: {'sequoia_only': sorted(set(left[key]) - set(right[key])),
                  'tahoe_only': sorted(set(right[key]) - set(left[key]))}
            if key in left and key in right else None
            for key in sorted(left.keys() | right.keys())}
