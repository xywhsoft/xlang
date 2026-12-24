"""Verify the xhttp-policy candidate with real package loads and standalone binaries."""

import argparse
from functools import partial
import json
import os
from pathlib import Path
import shutil

from check_xhttp_native import ENGINE_NAMES
from check_xjwt import ROOT, binary_imports, run, sha256


PACKAGE = ROOT / "lib/bindings/xhttp-policy"


EXAMPLES = {
    "cookie_snapshot": "0 1 color blue",
    "cookie_buffer": "theme=dark",
    "cache_parts": "4 8 1 done",
    "cache_remove": "1 1 0",
    "cache_preconditions": "v1 not modified",
    "cache_head_update": "update then stale",
    "custom_cache": "stored public, skipped private",
    "read_only_cache": "catalog available after writer closed",
    "prepare_digest_request": "prepared one catalog request",
    "choose_digest_policy": "selected auth-int for catalog",
    "expire_guard_entries": "one expired entry removed",
    "verify_nonce": "nonce verified for example.test",
    "choose_retry_delay": "800",
    "prepare_a_redirect": "GET https://shop.example/receipt#order",
    "public_suffix": "public suffix rejected",
    "remember_a_cookie": "theme=dark",
    "copy_response_cookies_to_a_request": "theme=dark; lang=zh",
    "decide_whether_to_reuse_response": "reuse with Age 17\nvalidate before reuse",
    "prepare_conditional_cache_request": "If-None-Match \"revision-7\"",
    "select_304_cache_entries": "update candidate 1",
    "list_cache_invalidation_targets": "https://example.test/items\nhttps://example.test/items/7",
    "find_uncached_bytes": "request bytes 0 1\nrequest bytes 5 9",
    "combine_cached_fragments": "complete representation 0 9",
    "match_vary_cache_record": "matches en, separates fr and other-shop",
    "update_cached_version": "replaced response; previous version still readable",
}


def artifacts(package):
    # Windows may supply the SDK under a short (8.3) temporary path.
    # Compare resolved paths on both sides of the containment check.
    package = package.resolve()
    manifest = json.loads((package / "xlang.package.json").read_bytes())
    native = manifest["native"]
    variant = (package / native["variants"]["static"]).resolve()
    if not variant.is_relative_to(package):
        raise ValueError("the static manifest is outside its package root")
    static = json.loads(variant.read_bytes())
    links = manifest["links"]
    if not links:
        link, = [key for key in manifest["loadlibs"] if Path(key).name == native["loadName"]]
        links = [link]
    choice = {
        "dynamic": (package / links[0]).resolve(),
        "static": (variant.parent / static["links"][0]).resolve(),
    }
    if not all(file.is_relative_to(package) for file in choice.values()):
        raise ValueError("the selected package references an artifact outside its root")
    if sha256(choice["dynamic"]) != native["sha256"] or sha256(choice["static"]) != static["native"]["sha256"]:
        raise ValueError("the xhttp-policy stack does not match its native manifests")
    return choice


def policy_cases(package):
    return {
        "custom-cache": (PACKAGE / "test/custom_cache_contract.xl", [],
                         "xhttp-policy custom cache replies, versions and scope passed"),
        "custom-cache-failures": (PACKAGE / "test/custom_cache_failures.xl", [],
                                  "xhttp-policy custom cache failure and allocation recovery passed"),
        "custom-cache-example": (package / "examples/custom_cache.xl", [], EXAMPLES["custom_cache"]),
        "cache-readonly": (PACKAGE / "test/cache_read_only_contract.xl", [],
                           "xhttp-policy read-only backend, allocation and reference ownership passed"),
        "cache-readonly-example": (package / "examples/read_only_cache.xl", [],
                                   EXAMPLES["read_only_cache"]),
        "digest-session": (PACKAGE / "test/digest_session_contract.xl", [],
                           "xhttp-policy owned sessions, request plans and verified receipts passed"),
        "digest-session-oom": (PACKAGE / "test/digest_session_failures.xl", [],
                               "xhttp-policy prepared request allocation recovery passed"),
        "digest-prepare": (package / "examples/prepare_digest_request.xl", [], EXAMPLES["prepare_digest_request"]),
        "digest-policy": (PACKAGE / "test/digest_policy_contract.xl", [],
                          "xhttp-policy challenge selection, copied views and output buffers passed"),
        "digest-choose": (package / "examples/choose_digest_policy.xl", [], EXAMPLES["choose_digest_policy"]),
        "digest-guard": (PACKAGE / "test/digest_guard_contract.xl", [],
                         "xhttp-policy nonce boundaries and bounded replay guard passed"),
        "digest-guard-oom": (PACKAGE / "test/digest_guard_failures.xl", [],
                             "xhttp-policy replay guard allocation recovery passed"),
        "digest-expiry": (package / "examples/expire_guard_entries.xl", [], EXAMPLES["expire_guard_entries"]),
        "digest-nonce": (package / "examples/verify_nonce.xl", [], EXAMPLES["verify_nonce"]),
        "transfer": (PACKAGE / "test/transfer_contract.xl", [],
                     "xhttp-policy retry limits and redirect ownership passed"),
        "redirect-oom": (PACKAGE / "test/redirect_allocation_failures.xl", [],
                         "xhttp-policy redirect allocation failure and rollback passed"),
        "retry-example": (package / "examples/choose_retry_delay.xl", [], EXAMPLES["choose_retry_delay"]),
        "redirect-example": (package / "examples/prepare_a_redirect.xl", [],
                             EXAMPLES["prepare_a_redirect"]),
        "cookie-jar": (PACKAGE / "test/cookie_jar_contract.xl", [],
                       "xhttp-policy CookieJar selection, ownership and HTTP fields passed"),
        "cookie-jar-oom": (PACKAGE / "test/cookie_jar_allocation_failures.xl", [],
                           "xhttp-policy CookieJar allocation failures preserve the committed prefix"),
        "cookie-public-suffix": (PACKAGE / "test/public_suffix_contract.xl", [],
                                 "xhttp-policy suffix lifetime, domain scope and failed checks passed"),
        "public-suffix": (package / "examples/public_suffix.xl", [], EXAMPLES["public_suffix"]),
        "cookie-snapshot": (package / "examples/cookie_snapshot.xl", [], EXAMPLES["cookie_snapshot"]),
        "cookie-buffer": (package / "examples/cookie_buffer.xl", [], EXAMPLES["cookie_buffer"]),
        "cache-parts": (package / "examples/cache_parts.xl", [], EXAMPLES["cache_parts"]),
        "cache-remove": (package / "examples/cache_remove.xl", [], EXAMPLES["cache_remove"]),
        "cache-preconditions": (package / "examples/cache_preconditions.xl", [], EXAMPLES["cache_preconditions"]),
        "cache-head-update": (package / "examples/cache_head_update.xl", [], EXAMPLES["cache_head_update"]),
        "remember-cookie": (package / "examples/remember_a_cookie.xl", [], EXAMPLES["remember_a_cookie"]),
        "apply-cookies": (package / "examples/copy_response_cookies_to_a_request.xl", [], EXAMPLES["copy_response_cookies_to_a_request"]),
        "cookie-psl": (PACKAGE / "test/cookie_psl_contract.xl", [PACKAGE / "test/cookie_psl_peer.c"],
                       "xhttp-policy original native public suffix callback passed"),
        "cache-policy": (PACKAGE / "test/cache_policy_contract.xl", [],
                         "xhttp-policy store and reuse decisions passed"),
        "reuse-cached-response": (package / "examples/decide_whether_to_reuse_response.xl", [],
                                  EXAMPLES["decide_whether_to_reuse_response"]),
        "cache-validation": (PACKAGE / "test/cache_validate_contract.xl", [],
                             "xhttp-policy validators, 304 updates and invalidation passed"),
        "cache-validation-rollback": (PACKAGE / "test/cache_validate_failures.xl", [],
                                      "xhttp-policy cache candidate and index writer rollback passed"),
        "conditional-cache-request": (package / "examples/prepare_conditional_cache_request.xl", [],
                                      EXAMPLES["prepare_conditional_cache_request"]),
        "choose-304-cache-entries": (package / "examples/select_304_cache_entries.xl", [], EXAMPLES["select_304_cache_entries"]),
        "cache-invalidation-targets": (package / "examples/list_cache_invalidation_targets.xl", [],
                                       EXAMPLES["list_cache_invalidation_targets"]),
        "cache-range": (PACKAGE / "test/cache_range_contract.xl", [],
                        "xhttp-policy cache fragments, missing ranges and combination passed"),
        "cache-range-rollback": (PACKAGE / "test/cache_range_failures.xl", [],
                                 "xhttp-policy cache range projection and rollback passed"),
        "cache-missing-bytes": (package / "examples/find_uncached_bytes.xl", [], EXAMPLES["find_uncached_bytes"]),
        "cache-combine-fragments": (package / "examples/combine_cached_fragments.xl", [], EXAMPLES["combine_cached_fragments"]),
        "cache-store": (PACKAGE / "test/cache_store_contract.xl", [],
                        "xhttp-policy cache record ownership, Vary and memory store passed"),
        "cache-store-rollback": (PACKAGE / "test/cache_store_failures.xl", [],
                                 "xhttp-policy cache allocation rollback and capacity rejection passed"),
        "cache-vary-record": (package / "examples/match_vary_cache_record.xl", [], EXAMPLES["match_vary_cache_record"]),
        "cache-update-version": (package / "examples/update_cached_version.xl", [], EXAMPLES["update_cached_version"]),
        "cache-replace-race": (PACKAGE / "test/cache_store_race.xl", [PACKAGE / "test/cache_store_race_peer.c"],
                               "xhttp-policy concurrent replacement commits one version"),
        "binding": (PACKAGE / "test/native_binding_contract.xl", [PACKAGE / "test/native_binding_peer.c"],
                    "xhttp-policy rejects mismatched ABI and dependency addresses"),
    }


def check(xl, out, timeout):
    out.mkdir(parents=True)
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    execute = partial(run, timeout=timeout)
    peer = xl.parent / "extlibs/xhttp"
    package = xl.parent / "extlibs/xhttp-policy"
    policy_artifacts = artifacts(package)
    peer_artifacts = artifacts(peer)
    images = [policy_artifacts["dynamic"], peer_artifacts["dynamic"]]
    image_names = {file.name.lower() for file in images}
    cases = policy_cases(package)
    report = {
        "compiler": execute([xl, "--version"], out, env),
        "toolchainSha256": {xl.name: sha256(xl), **{
            name: sha256(xl.parent / name) for name in (("xl.dll", "xlc.dll") if os.name == "nt" else ("libxl.so", "libxlc.so"))
        }},
        "artifacts": {path.name: sha256(path) for path in [*policy_artifacts.values(), *peer_artifacts.values()]},
        "cases": {},
    }
    for name, (source, native, expected) in cases.items():
        args = [source, *native, "--inc-path", PACKAGE / "test"]
        execute([xl, "check", *args], out, env, "ok")
        case = {"jit": {}, "standalone": {}}
        for mode in (("auto", "dynamic") if name == "binding" else ("auto", "static", "dynamic")):
            case["jit"][mode] = execute([xl, "run", *args, "--native-linkage", mode], out, env, expected)
        modes = ("dynamic",) if name == "binding" else ("auto", "static", "dynamic")
        for mode in modes:
            work = out / name / mode
            work.mkdir(parents=True)
            image = work / ("check.exe" if os.name == "nt" else "check")
            inputs = work / "inputs.json"
            execute([xl, "build", *args, "--native-linkage", mode, "--input-report", inputs, "-o", image], work, env)
            compiled = json.loads(inputs.read_bytes())
            actual = {Path(item["path"]).resolve(): item.get("sha256", "").lower() for item in compiled["files"]}
            choice = "static" if mode == "auto" else mode
            selected = (policy_artifacts[choice], peer_artifacts[choice])
            if not compiled["complete"] or compiled.get("XLANG_PACKAGE_PATH") or any(
                actual.get(file) != sha256(file) for file in selected
            ):
                raise ValueError(f"{name} {mode} did not select both matched extension artifacts")
            needed = binary_imports(image, work, env, execute)
            imports = {item.lower() for item in needed}
            if ENGINE_NAMES & imports or (image_names & imports) != (image_names if mode == "dynamic" else set()):
                raise ValueError(f"{name} {mode} has unexpected native imports: {needed}")
            active = dict(env)
            if mode == "dynamic":
                for library in images:
                    shutil.copy2(library, work / library.name)
                if os.name != "nt":
                    active["LD_LIBRARY_PATH"] = str(work)
            case["standalone"][mode] = {
                "imageSha256": sha256(image), "inputsSha256": sha256(inputs), "imports": needed,
                "stdout": execute([image], work, active, expected),
            }
        report["cases"][name] = case
        print(f"xhttp-policy {name} qualified", flush=True)
    (out / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--timeout", type=int, default=120)
    args = parser.parse_args()
    try:
        check(args.xl.resolve(), args.out.resolve(), args.timeout)
    except (OSError, ValueError, KeyError, RuntimeError) as error:
        parser.exit(1, f"xhttp-policy verification failed: {error}\n")
    print(args.out.resolve() / "report.json")


if __name__ == "__main__":
    main()
