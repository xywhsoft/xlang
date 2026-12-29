"""Run offline model tests and lessons against source or restored providers."""

import argparse
import json
import os
import subprocess
from pathlib import Path

from check_xhttp_client import verify
from check_xhttp_policy import artifacts
from check_xjwt import sha256
from check_xllm_host import BINDINGS, PRODUCTS, VERSION, check_session_contract
from xrt_runtime_readme import check_readme


CONTRACTS = {
    "xllm": {
        "checkpoint_contract": "xllm scoped checkpoint, duplicate rejection and replay passed",
        "exchange_contract": "xllm exchange, response ownership and expired views passed",
        "request_conditions_contract": "xllm request conditions, body limit and reported usage passed",
        "stream_replay": "xllm offline event delivery and expiration passed",
        "stream_local": "xllm live SSE event arms and deferred parsing passed",
        "stream_cancel": "xllm callback cancellation at parse and completion passed",
        "stream_failure_contract": "xllm interrupted drafts and refusals classified without replay",
        "stream_tag": "xllm event union rejects unrelated fields passed",
        "stream_owner": "xllm retained events, early close and pending cycle passed",
        "hook_replay": "xllm request and client replay hooks passed",
        "hook_rewrite": "xllm clone, wire replacement and final response passed",
        "invalid_batch": "xllm invalid batch rejected before all tool hooks",
        "hook_tools": "xllm selective tool drop, rewrite and block compaction passed",
        "hook_snapshot": "xllm default replacement during operation and async snapshot passed",
        "hook_scope": "xllm expired callback views, NUL rejection and captured request guard passed",
        "hook_abort": "xllm four rejection stages and replacement cleanup passed",
        "hook_retry": "xllm local retry, suppression and post-receive body hooks passed",
        "views": "xllm immutable message and tool views, shared lifetime and replacement passed",
        "trust_loopback": "xllm snapshot precedence, HTTPS call lifetime and wrong host rejection passed",
        "trust_rollback": "xllm trusted creation rollback and snapshot reuse passed",
        "shared_engine_contract": "xllm engine pins, builtin validation and call retirement passed",
        "shared_engine_rollback": "xllm engine creation rollback and retry passed",
        "call_future": "xllm future timeout, cancellation, independent references and shutdown passed",
        "call_future_allocations": "xllm future admission rollback and reuse passed",
        "async_call": "xllm async starts, wait, cancel, future access and client retention passed",
        "history": "xllm compatibility history, deep copies, indexed fields and bounds passed",
        "complete": "xllm completion, local JSON, SSE assembly, rate limit, deadline and response lifetime passed",
        "client": "xllm client defaults, profiles, immutable configuration and offline bodies passed",
        "profile": "xllm builtins, profile limits, request capabilities and error reuse passed",
        "request": "xllm request fields, deadlines, deep messages and tool defaults passed",
        "replay_scope": "xllm replay roles, formats and identity bounds passed",
        "part_message": "xllm message, parts, optional strings, indexed copies and tools passed",
        "data_allocations": "xllm owner allocation, copied fields and cleanup passed",
        "estimate_contract": "xllm text estimates, NUL rejection and retry passed",
        "name_contract": "xllm error code, domain, stage and finish reason names passed",
        "allocations": "xllm scalar allocation check and name copy recovery passed",
    },
    "xllm-session": {
        "single_asset_copy": "xllm-session single asset validation, independent copy and reload passed",
        "result_metadata": "xllm-session result assets, delivery, UTF-8 span and source references passed",
        "bind_request_contract": "xllm-session conditions, budgets and loan generations passed",
        "prefix_checkpoint": "xllm-session compact response, non-shrinking rejection and retained suffix passed",
        "stream_dispatch": "xllm-session events across saved, copied, direct and asynchronous requests passed",
        "stream_rounds": "xllm-session event delivery through tool execution and the final answer passed",
        "bound_trust": "xllm-session fork outlives the trusted model transport",
        "bound_engine": "xllm-session fork outlives the shared model transport",
        "client_hooks": "xllm-session request and client hook precedence across snapshot and fork passed",
        "client_hooks_cycle": "xllm-session model callback ownership cycles exercised",
        "test_call": "xllm-session exchange timeout rollback and replacement client passed",
        "test_reply": "xllm-session independent input, single reply, assistant tool copy and usage passed",
        "test_forward": "xllm-session forked exchange history and explicit loopback fallback passed",
        "test_proxy": "xllm-session exchange delegates once to loopback after session close passed",
        "test_rounds": "xllm-session model override, exactly once tool execution and second-round usage passed",
        "test_scope": "xllm-session exchange errors, rate limits and expired views passed",
        "test_cycle": "xllm-session forked exchange and client to session callback cycles passed",
        "checkpoint_guard": "xllm-session exclusive checkpoint and journal path checks passed",
        "test_checkpoint": "xllm-session busy guard and exchange reuse after checkpoint restore passed",
        "strategy_history": "xllm-session previous summary, embedded NUL rejection and output preservation passed",
        "strategy": "xllm-session custom cut point and reset passed",
        "strategy_flow": "xllm-session five compaction callbacks, builtin delegation, explicit usage and expired views passed",
        "strategy_retry": "xllm-session explicit abort, plan failure, missing and rejected output, retry passed",
        "strategy_branch": "xllm-session inherited strategy and event owner independent of parent passed",
        "strategy_cycle": "xllm-session combined hook and strategy cycles exercised",
        "strategy_plan": "xllm-session invalid split, populated refusal and split-turn prefix passed",
        "hooks_cache": "xllm-session latest pinned preface reaches the wire without replacing the summary passed",
        "hooks_abort": "xllm-session abort callbacks, transaction guard and retry passed",
        "hooks_pair": "xllm-session orphan result and partial tool history refused before retry passed",
        "hooks_cycle": "xllm-session retained writer callback cycles exercised",
        "hooks": "xllm-session event snapshot and hook removal passed",
        "hooks_render": "xllm-session request copy, expired hook views, rejected edits and history invalidation passed",
        "hooks_fork": "xllm-session inherited event hook after parent reset and close passed",
        "hooks_summary": "xllm-session request-only summary replacement and omission preserve the ledger passed",
        "run": "xllm-session missing client, empty prompt and invalid round limit refused before dispatch passed",
        "run_rounds": "xllm-session two-round tool loop, model override and final usage passed",
        "run_resume": "xllm-session pause, persisted pending tool, single resume and six expired views passed",
        "run_fail": "xllm-session deadline, cancellation, hook failure and committed tool result across retry passed",
        "run_limit": "xllm-session round limit and resume without repeating completed tools passed",
        "run_cancel": "xllm-session cancellation during a model round and transport details passed",
        "run_disconnect": "xllm-session closed model connection with a pending user turn passed",
        "view": "xllm-session nonempty requests reject extra renders without retaining the wrong writer",
        "view_lifetime": "xllm-session views survive file notes and expire after close, append, truncate, turn or clear",
        "view_replace": "xllm-session snapshot replacement detaches session views and cancellation passed",
        "view_dispatch": "xllm-session request view synchronous dispatch and independent response passed",
        "view_async": "xllm-session request view asynchronous client after writer and request close passed",
        "view_prefix": "xllm-session existing prefixes survive a rejected render unchanged",
        "driver": "xllm-session prompt retention, NUL rejection, busy guard, fork and deadline rollback passed",
        "driver_recover": "xllm-session profile, narrowed budget and explicit client after journal recovery passed",
        "driver_calls": "xllm-session two models, fork, borrowed prompt, retained replies and rate limit passed",
        "driver_compact": "xllm-session primary reply retained through failed compaction and explicit retry passed",
        "compact": "xllm-session compaction plan, prompt budget, quality, usage and retry passed",
        "compact_close": "xllm-session explicit and implicit abort, detached transaction and surviving summary passed",
        "compact_log": "xllm-session summary snapshots, usage, journal replay and checkpoint passed",
        "compact_pressure": "xllm-session overflow, compaction abort and preserved history passed",
        "storage": "xllm-session checkpoints, journal-only recovery and torn tail replay passed",
        "restore": "xllm-session detached byte restore, exact limits, deadline and cancellation passed",
        "flush_error": "xllm-session independent flush error and diagnostic lifetime passed",
        "snapshot": "xllm-session immutable config, pending calls, file ledger and request replacement passed",
        "snapshot_pressure": "xllm-session captured overflow and atomic request retry passed",
        "snapshot_threads": "xllm-session independent snapshot readers and creator-only destinations passed",
        "ledger": "xllm-session ledger projections, branch boundaries and independent render passed",
        "pending": "xllm-session pending tools, indexed parts and completed pair boundaries passed",
        "ledger_usage": "xllm-session model response, explicit usage and budget overflow passed",
        "session": "xllm-session creation, typed budgets, turn transitions and retained configuration passed",
        "session_profiles": "xllm-session split limits, inheritance and stable profile switch passed",
        "session_allocations": "xllm-session configuration text rollback, NUL and allocation retry passed",
        "reserve_contract": "xllm-session reserve floors, caps, rounding and 64-bit maximum passed",
        "state_contract": "xllm-session state names and unknown value passed",
        "allocations": "xllm-session scalar allocation check and name copy recovery passed",
        "import_only": "xllm-session import passed",
        "profile_contract": "xllm models and session reserves passed",
    },
}
EXAMPLES = {
    "xllm": {"checkpoint": "checkpoint true\nassistant text false",
             "offline_exchange": "200 welcome",
             "request_conditions": "tool budget true\nsame conditions true\nnew content true",
             "estimate_text": "2\n4", "diagnostic_names": "xllm.parser parse parse",
             "message_budget": "12\n14", "text_part": "first second", "file_part": "1 3\n0 3",
             "tool_arguments": 'today {}\ncalendar {"day":1}', "request_messages": "2 Hello",
             "stream_receipt": "local.42 200 unfinished",
             "classify_stream_failure": "interrupted server_error\nrefused insufficient_quota",
             "reuse_message": "几点出发？\n八点。",
             "request_time": "250\n-1 0", "request_options": "false\ntrue 256",
             "request_cancel": "-3 5", "start_reject": "request output limit exceeds the model profile",
             "trust_model": "trusted client ready",
             "media_parts": "14 2\nhttps://example.invalid/pixel.png",
             "profile_binding": "local-chat true",
             "request_limits": "high <end>\n{\"seed\":7}\nlength",
             "tool_result_paths": "sum-1 5\nsum-1 5",
             "replay_history": "history hello",
             "message_metadata": "demo {\"trace\":7}\nnote",
             "shared_engine": "first welcome\nsecond welcome",
             "wait_transport": "timeout\nready\nwelcome",
             "start_local": "false\nwelcome", "start_cancel": "true true",
             "shared_message": "first second", "shared_tools": "0 1\nsum 0",
             "shared_requests": "2 1\nbrief lookup",
             "stream_text": "welcome 7", "stream_usage": "5", "stream_wait": "200",
             "stream_stop": "-1 true\n-3 true", "stream_live": "checking", "stream_tools": '{"day":1} {}',
             "wire_replay": "welcome",
             "hook_clone": "true\nwelcome\n1",
             "hook_tool": "1 second\ntrue",
             "hook_review": "welcome\ntrue",
             "hook_inherit": "true\nwelcome",
             "history_text": "你好 false", "history_request": "brief question", "history_response": "2 welcome",
             "complete_timeout": "-2 4", "complete_local": "200 welcome",
             "complete_usage": "3 2 5", "complete_message": "welcome",
             "client_defaults": "1800000 65536\n5000 512", "client_profile": "glm-5.2 131072",
             "client_recover": "client model does not match the model profile\n0",
             "client_body": '{"model":"local","messages":[{"role":"user","content":"hi"}],"store":false,"max_tokens":64}',
             "profile_lookup": "glm-5.2-coding 1000000\n999999 131072",
             "profile_limits": "true\nfalse", "profile_custom": "true\nfalse\ntrue",
             "profile_errors": "request model does not match the active model profile\nprovider-response false\ntrue 0",
             "request_tools": 'today\n{"type":"object","properties":{}}'},
    "xllm-session": {"reference_asset": "笔记.txt 5\ntrue",
                     "single_asset": "笔记.txt 5",
                     "task_delivery": "42 true\n42 false",
                     "bind_request": "2 welcome",
                     "prefix_history": "2 3\nold request old reply",
                     "safety_budget": "8000\n9000\n32000", "output_budget": "8192",
                     "state_names": "user_appended\nmodel_in_flight",
                     "reuse_config": "general 4096\ndefault 131072",
                     "state_buffer": "model_in_flight\nidle",
                     "effective_budget": "204800 131072\n32768 8000 164032",
                     "window_modes": "100000\n107000", "first_turn": "1 2 2",
                     "abort_call": "model_in_flight\nuser_appended 1",
                     "change_model": "1 164032\n1 904464", "profile_override": "200000 general",
                     "prompt_history": "2 short\n1 detailed",
                     "reference_entry": "2 true\ntrue",
                     "file_notes": "1 1\nnotes.txt",
                     "branch_turn": "left right\n2",
                     "pending_result": "sum t1\n0",
                     "usage_feedback": "128 32",
                     "freeze_turn": "1 2",
                     "retain_snapshot": "guide.txt",
                     "replace_request": "1 first\n1 next",
                     "snapshot_reader": "1 1",
                     "save_reload": "hello",
                     "journal_resume": "1 true\n2",
                     "defer_checkpoint": "keep journal\nrestored 2",
                     "checkpoint_tail": "1 2",
                     "restore_bytes": "1 true",
                     "restore_limits": "true\ntrue",
                     "restore_cancel": "true\n0",
                     "summary_ready": "true false\ntrue",
                     "plan_summary": "2 4\ntrue false",
                     "abort_summary": "true\ntrue 4",
                     "check_summary": "true false\ntrue true",
                     "normalize_summary": "false true\ntrue true",
                     "commit_summary": "1 2 4",
                     "no_driver": "false\ntrue 1\n你好",
                     "bind_client": "false\ntrue",
                     "forward_driver": "true 1\ntrue 0",
                     "dispatch_local": "welcome 0",
                     "complete_local": "welcome 1",
                     "send_local": "welcome 2\nwelcome",
                     "borrow_messages": "2 今天",
                     "copy_or_borrow": "今天 今天",
                     "finish_borrow": "0 1 今天",
                     "tool_policy": "0 true\n0 1",
                     "tool_list_error": "false 0 1\n1 1",
                     "tool_rounds": "2 1 done\n4",
                     "round_limit": "1 1 false 3\n1 0 done 4",
                     "tool_pause": "1 count 1\ntrue 0 1\n1 done 4",
                     "observe_entries": "记录 1 1\n记录 1 2\n总数 3",
                     "render_message": "导出前两列\n请把表格中的第一列和第二列导出",
                     "render_tail": "1 2\n用两行回答",
                     "fork_hooks": "1\n2",
                     "compact_decision": "4 true\n4", "compact_cut": "2 4\ntrue",
                     "compact_gain": "compaction_no_gain\n0 核对两行。\n1 核对两行。",
                     "compact_prompt": "true true\nfalse", "compact_local": "2 30 5\ntrue 旧问题已回答",
                     "compact_with_defaults": "归档到第 2 条\n请在摘要中单列尚未解决的问题。",
                     "offline_reply": "你好 5\n2", "offline_retry": "true 模拟超时 1\n你好 1",
                     "watch_rounds": "count done 2",
             "snapshot_pending": "pending 1 0\nid-1 pixel",
             "snapshot_budget": "204800 164032\nsummary false 0",
             "journal_stop": "persistence error false\nmemory 2\njournal 1",
             "overflow_recovery": "compacted false\ngeneration 1 entries 4",
                     "offline_forward": "0\n2 打个招呼", "offline_tools": "2 1 工具返回 count = 1"},
}
CONTROLS = {
    "xllm": {
        "profile_control": ("profile_peer.c",
                            "xllm fixed buffers, cause, diagnostic flags, 64-bit counts and retry decisions passed"),
        "client_control": ("client_peer.c", "xllm client defaults and four offline JSON dialects match C"),
    },
    "xllm-session": {"model_control": ("model_peer.c", "0")},
}


def check_installed(root, peers):
    for name in peers:
        pkg, original = root / name, BINDINGS / name
        artifacts(pkg)
        manifest = json.loads((pkg / "xlang.package.json").read_bytes())
        baseline = json.loads((original / "xlang.package.json").read_bytes())
        if (manifest["name"] != name or (manifest["version"], manifest["abiVersion"]) != VERSION[name]
                or manifest["dependencies"] != baseline["dependencies"]):
            raise ValueError(f"stale {name} manifest")
        required = baseline["artifact"].get("runtimeSymbols", [])
        static = json.loads((pkg / manifest["native"]["variants"]["static"]).read_bytes())
        if (manifest["artifact"].get("runtimeSymbols", []) != [*required, "xl6HostXrtResolveV1"]
                or static["artifact"].get("runtimeSymbols", []) != required):
            raise ValueError(f"wrong {name} runtime symbols")
        if sha256(original / "native/data.c") != sha256(pkg / "native/data.c"):
            raise ValueError(f"stale {name} data adapter")
        for folder in ("vendor", "include", "examples", "src"):
            for path in (original / folder).rglob("*"):
                if path.is_file() and path.name != ".gitattributes" and sha256(pkg / path.relative_to(original)) != sha256(path):
                    raise ValueError(f"stale {name} input: {path}")
        check_readme(pkg, original, native=True)
    if "xllm-session" in peers:
        check_session_contract(root)


def check_profile_rejections(xl, out, source):
    out.mkdir()
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    if source:
        env["XLANG_PACKAGE_PATH"] = str(BINDINGS)
    checks = {
        "constructor": ("auto forged = m.BuiltinProfile()", "constructor call has no resolved class object ABI"),
        "handle": ("auto pointer = item.handle", "private class member is not accessible"),
        "mutate": ("item.maxOutputTokens = c_uint(1)", "class property assignment requires matching let"),
    }
    rejected = {}
    for name, (line, expected) in checks.items():
        path = out / (name + ".xl")
        path.write_text('import "xllm" as m\nfunc main(...) as int\n'
                        '    auto item = m.BuiltinProfile.find("glm-5")\n'
                        '    if item == null then throw RuntimeError "missing" end\n'
                        f'    {line}\n    return 0\nend\n', encoding="utf8")
        image = out / (name + (".exe" if os.name == "nt" else ""))
        result = subprocess.run([xl, "build", path, "-o", image], cwd=out, env=env,
                                capture_output=True, timeout=120)
        if result.returncode == 0 or expected.encode() not in result.stdout + result.stderr or image.exists():
            raise ValueError(f"unexpected rejection for {name}: {result.stdout!r} {result.stderr!r}")
        rejected[name] = dict(sourceSha256=sha256(path), diagnostic=expected)
    (out / "rejected.json").write_text(json.dumps(rejected, indent=2) + "\n", encoding="utf8")


def check(xl, out, source, name):
    peers = PRODUCTS if name == "xllm-session" else ("xllm",)
    if not source:
        check_installed(xl.parent / "extlibs", peers)
    if duplicates := (CONTRACTS[name].keys() | CONTROLS[name].keys()) & EXAMPLES[name].keys():
        raise ValueError(f"examples would overwrite test results for {name}: {sorted(duplicates)}")
    if {f.stem for f in (BINDINGS / name / "examples").glob("*.xl")} != EXAMPLES[name].keys():
        raise ValueError(f"unverified {name} lesson")
    if name == "xllm":
        out.parent.mkdir(parents=True, exist_ok=True)
        check_profile_rejections(xl, out.with_name(out.name + "-profile-invalid"), source)
    verify(xl, out, source, 240, source_root=BINDINGS / name, peers=peers, contracts=CONTRACTS[name],
           examples=EXAMPLES[name], native_controls=CONTROLS[name], control_includes=(BINDINGS / name / "test",))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("name", choices=PRODUCTS)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--source", action="store_true")
    args = parser.parse_args()
    check(args.xl.resolve(), args.out.resolve(), args.source, args.name)
