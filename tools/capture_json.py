"""Reject ambiguous measurement fields at every JSON object depth."""


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError("duplicate capture key")
        result[key] = value
    return result
