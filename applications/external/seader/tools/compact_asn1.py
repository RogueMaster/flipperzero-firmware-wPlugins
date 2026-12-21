"""Annotate asn1c descriptor initializers for the optional Seader BER/DER layout."""

from pathlib import Path
import re


TABLE = re.compile(
    r"^(?:static )?asn_TYPE_(?:descriptor|member)_t asn_.*?^};", re.M | re.S
)


def annotate(match):
    # Leave enum mappings and wire tags alone. Only descriptor metadata is optional.
    table = re.sub(
        r'^([ \t]*)("[^"\n]*")', r"\1SEADER_ASN_NAME(\2)", match[0], flags=re.M
    )
    table = re.sub(
        r"^([ \t]*)\{ 0, 0, +(\w+) \},", r"\1SEADER_ASN_CHECK(\2),", table, flags=re.M
    )
    if "SEADER_ASN_NAME(" not in table or "SEADER_ASN_CHECK(" not in table:
        raise ValueError(
            f"Unexpected generated table layout in {table.splitlines()[0]}"
        )
    return table


def main():
    for path in sorted(Path("lib/asn1").glob("*.c")):
        source = path.read_text()
        annotated = TABLE.sub(annotate, source)
        if source != annotated:
            path.write_text(annotated)


if __name__ == "__main__":
    main()
