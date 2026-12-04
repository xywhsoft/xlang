"""Check the actual output of the XML space examples with minidom."""
from pathlib import Path
import sys
from xml.dom import Node, minidom


def children(node, kind):
    return [child for child in node.childNodes if child.nodeType == kind]


def check(path):
    with minidom.parseString(path.read_bytes()) as document:
        root = document.documentElement
        (keep, normal) = children(root, Node.ELEMENT_NODE)
        assert root.tagName == "doc"
        assert [keep.tagName, normal.tagName] == ["keep", "normal"]
        nested, reset, after = children(keep, Node.ELEMENT_NODE)
        assert [nested.tagName, reset.tagName, after.tagName] == ["nested", "reset", "after"]
        assert keep.getAttributeNS("http://www.w3.org/XML/1998/namespace", "space") == "preserve"
        assert reset.getAttributeNS("http://www.w3.org/XML/1998/namespace", "space") == "default"
        for node, tag in [(nested, "value"), (reset, "leaf"), (after, "v"), (normal, "leaf")]:
            (leaf,) = children(node, Node.ELEMENT_NODE)
            assert leaf.tagName == tag and not leaf.childNodes
        for node in (keep, nested, after):
            assert not children(node, Node.TEXT_NODE), (path, node.tagName)
        for node, text in [(reset, ["\n      ", "\n    "]), (normal, ["\n    ", "\n  "])]:
            assert [child.data for child in children(node, Node.TEXT_NODE)] == text, path


if __name__ == "__main__":
    paths = sys.argv[1:]
    if not paths:
        raise SystemExit("Provide one or more example output files")
    for arg in paths:
        check(Path(arg))
    print(f"XML whitespace oracle: {len(paths)} outputs PASS")
