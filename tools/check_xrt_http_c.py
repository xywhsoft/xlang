"""Check HTTP C examples against the installed XRT headers and loopback engine."""

import argparse
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory

from check_xrt_companions import digest, execute


CASES = {
    "stdlib_url_c": "url",
    "stdlib_query_c": "query",
    "stdlib_http_client_c": (
        "engine_start server_start base_url client_create http_get http_request_object http_post "
        "http_request_method http_response_metadata http_call_info http_async_wait http_async "
        "http_stream_wait http_stream http_stream_abort_wait http_stream_abort http_async_cancel_request "
        "http_async_cancel client_drain client_close server_drain server_close engine_close"
    ),
    "stdlib_http_server_c": (
        "engine_start router_create listen_address server_start client_create get_response post_response "
        "form_response multipart_response stream_response any_response cookie_response response_meta "
        "raw_response callback_count client_drain client_close server_drain server_close engine_close"
    ),
}
FILES = ["http_example.h", *(key + ".c" for key in CASES)]


def check(xl, out, timeout=300, repeats=5):
    runtime = xl.parent
    if out.is_relative_to(runtime) or repeats < 1 or timeout < 1:
        raise ValueError("choose a fresh directory outside the SDK and positive limits")
    out.mkdir(parents=True)
    results = {}
    examples = runtime / "examples/http_apps"
    for key, labels in CASES.items():
        with TemporaryDirectory(dir=out, prefix="case-") as folder:
            work = Path(folder).resolve()
            source = examples / (key + ".c")
            expected = "".join(label + "=ok\n" for label in labels.split()).encode("ascii")
            if execute([xl, "run", source], work, key + "-jit", timeout) != expected:
                raise ValueError(f"{key} JIT output differs")
            image = work / (key + (".exe" if os.name == "nt" else ""))
            inputs = work / (key + "-inputs.json")
            execute([xl, "build", source, "--input-report", inputs, "-o", image], work, key + "-build", timeout)
            data = json.loads(inputs.read_bytes())
            if not data["complete"] or data.get("XLANG_PACKAGE_PATH"):
                raise ValueError(f"incomplete or overridden inputs for {key}")
            files = {Path(row["path"]).resolve(): row["sha256"].lower() for row in data["files"]}
            packages = ["xhttp"]
            if key.startswith("stdlib_http_"):
                packages.extend(["xhttp-policy", "xhttp-client", "xhttp-server"])
            headers = [runtime / "extlibs" / name / "vendor" / (name + ".h") for name in packages]
            for path in [source, examples / "http_example.h", *headers]:
                if files.get(path) != digest(path):
                    raise ValueError(f"missing or changed input {path}")
            for index in range(repeats):
                if execute([image], work, f"{key}-aot-{index}", timeout) != expected:
                    raise ValueError(f"{key} AOT output differs on run {index + 1}")
            results[key] = dict(source=digest(source), binary=digest(image), inputs=digest(inputs),
                                headers={item.name: digest(item) for item in headers},
                                assertions=len(labels.split()), repeats=repeats)
        print("PASS", key, flush=True)
    (out / "results.json").write_text(json.dumps(results, indent=2) + "\n", encoding="utf8")
    return results


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True, help="xl beside the installed examples and extlibs")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--timeout", type=int, default=300)
    parser.add_argument("--repeats", type=int, default=5)
    args = parser.parse_args()
    check(args.xl.resolve(), args.out.resolve(), args.timeout, args.repeats)
