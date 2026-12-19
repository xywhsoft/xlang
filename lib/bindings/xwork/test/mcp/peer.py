"""Deterministic local stdio peer used only by the XWORK integration test."""

import json
import sys


def handle(method, params):
    if method == "initialize":
        return {
            "protocolVersion": params["protocolVersion"],
            "capabilities": {"tools": {"listChanged": True}, "resources": {}},
            "serverInfo": {"name": "books", "version": "1.0"},
        }
    if method == "tools/list":
        return {"tools": [{
            "name": "count", "description": "Count example books",
            "inputSchema": {"type": "object", "properties": {}, "additionalProperties": False},
            "annotations": {"readOnlyHint": True, "destructiveHint": False, "openWorldHint": False},
        }, {
            "name": "lookup", "description": "Look up a book by title",
            "inputSchema": {
                "type": "object", "properties": {"title": {"type": "string"}},
                "required": ["title"], "additionalProperties": False,
            },
        }]}
    if method == "tools/call":
        assert params["name"] == "count" and params["arguments"] == {}
        return {"content": [{"type": "text", "text": "three books"}], "isError": False}
    if method == "resources/list":
        return {"resources": [{"uri": "books://catalog", "name": "catalog", "mimeType": "text/plain"}]}
    raise AssertionError(method)


if __name__ == "__main__":
    for line in sys.stdin:
        message = json.loads(line)
        method = message.get("method", "")
        with open(sys.argv[1], "a", encoding="utf8") as trace:
            trace.write(method + "\n")
        if "id" in message:
            result = handle(method, message.get("params", {}))
            print(json.dumps({"jsonrpc": "2.0", "id": message["id"], "result": result}), flush=True)
