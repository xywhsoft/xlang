"""Expected stdout for installed XRT lessons. Keep the allowlist in the package tests."""

from pathlib import PurePosixPath
import re


def _outputs(*groups):
    values = {}
    for group in groups:
        for key, output in group.items():
            stem = key.removesuffix(".xl")
            if not re.fullmatch(r"[a-zA-Z0-9_-]+(?:/[a-zA-Z0-9_-]+)*", stem):
                raise ValueError(f"invalid lesson path {key!r}")
            if not isinstance(output, str) or stem in values:
                raise ValueError(f"invalid or duplicate lesson output for {stem}")
            values[stem] = output
    return values


def _mqtt(hosted):
    import check_xmqtt_store as store
    import check_xmqtt_wire as wire

    groups = [wire.EXAMPLES, wire.PROPERTY_EXAMPLES, wire.COMPAT_EXAMPLES, wire.CODEC_EXAMPLES,
              wire.NEGOTIATION_EXAMPLES, wire.SESSION_EXAMPLES, wire.IMAGE_EXAMPLES, wire.JOURNAL_EXAMPLES,
              {key: store.PROGRAMS[key] for key in sorted(store.EXAMPLES)}]
    if hosted:
        import check_xmqtt_native_variants as native
        import check_xmqtt_server_ws as ws
        import check_xmqtt_tcp_client as tcp

        groups.extend([native.WORKER_EXAMPLES, tcp.EXAMPLES, {
            "commit_a_typed_inbox_batch": native.WRITER_DEMO,
            "compact_a_running_store": native.ONLINE_DEMO,
            "measure_a_live_checkpoint": native.CALLBACK_DEMO,
            "forward_a_local_mqtt_message_over_websocket": ws.EXAMPLE,
        }])
    return _outputs(*groups)


def catalog(*, hosted_mqtt):
    """Explicit test expectations only. A new file never becomes runnable by discovery."""
    import check_xacme_offline as acme
    import check_xcron as cron
    import check_xhttp_client as client
    import check_xhttp_policy as policy
    import check_xhttp_server as server
    import check_xhttp_url as http
    import check_ximap as imap
    import check_xjwt as jwt
    import check_xllm as llm
    import check_xmail_content as mail
    import check_xoauth2 as oauth
    import check_xpop3 as pop
    import check_xredis as redis
    import check_xrpc as rpc
    import check_xrudp as rudp
    import check_xsmtp as smtp
    import check_xssh as ssh
    import check_xtp as tp
    import check_xwork as work
    import check_xws as ws
    import check_xws_client as ws_client
    import check_xws_group as ws_group
    import check_xws_server as ws_server

    return {
        "xacme": _outputs({PurePosixPath(path).name: text for path, text in acme.CASES.items()
                           if path.startswith("examples/")}, {"read_account": "Account PEM bytes:  8"}),
        "xcron": _outputs(cron.EXAMPLES),
        "xhttp": _outputs(http.URL_EXAMPLES, http.MESSAGE_EXAMPLES, http.STREAM_EXAMPLES),
        "xhttp-client": _outputs(client.EXAMPLES),
        "xhttp-policy": _outputs(policy.EXAMPLES),
        "xhttp-server": _outputs(server.EXAMPLES),
        "ximap": _outputs(imap.EXAMPLES),
        "xjwt": _outputs(jwt.EXAMPLES),
        "xllm": _outputs(llm.EXAMPLES["xllm"]),
        "xllm-session": _outputs(llm.EXAMPLES["xllm-session"]),
        "xmail": _outputs(mail.EXAMPLES),
        "xmqtt": _mqtt(hosted_mqtt),
        "xoauth2": _outputs(oauth.EXAMPLES),
        "xpop3": _outputs(pop.EXAMPLES),
        "xredis": _outputs(redis.EXAMPLES),
        "xrpc": _outputs(rpc.EXAMPLES),
        "xrudp": _outputs(rudp.EXAMPLES),
        "xsmtp": _outputs(smtp.EXAMPLES),
        "xssh": _outputs(ssh.EXAMPLES),
        "xtp": _outputs(tp.EXAMPLES, tp.WS_EXAMPLES),
        "xwork": _outputs(work.EXAMPLES),
        "xws": _outputs(ws.CONFIG_EXAMPLES, ws.FRAME_LESSONS),
        "xws-client": _outputs(ws_client.EXAMPLES),
        "xws-group": _outputs(ws_group.GROUP_EXAMPLES, ws_group.BROADCAST_EXAMPLES),
        "xws-server": _outputs(ws_server.EXAMPLES),
    }


def reviewed_programs(checks, selection):
    by_package = catalog(hosted_mqtt=bool(checks["packages"]["xmqtt"].get("static")))
    cases = []
    for name in selection:
        prefix = f"extlibs/{name}/examples/"
        programs = {path[len(prefix):].removesuffix(".xl") for path, record in checks["examples"].items()
                    if path.startswith(prefix) and record.get("role") == "program"}
        expected = by_package[name]
        if programs != expected.keys():
            raise ValueError(f"{name} example review required, unknown {sorted(programs - expected.keys())}, "
                             f"missing {sorted(expected.keys() - programs)}")
        cases.extend((name, stem, expected[stem]) for stem in sorted(expected))
    return cases
