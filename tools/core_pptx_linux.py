"""Exercise the PPTX writer in RAM and validate the returned OOXML packages on the host."""
from pathlib import Path


PRESENTATIONS = ("harvest", "table", "briefing", "notes", "roundtrip")
IMAGES = ("notes", "roundtrip")


def arguments(source):
    if source.stem not in PRESENTATIONS:
        return ""
    return f" {source.stem}.pptx" + (" /sample.png" if source.stem in IMAGES else "")


def outputs(stem):
    if stem not in PRESENTATIONS:
        return ()
    name = f"{stem}.pptx"
    return (name, name + ".cleared.pptx") if stem == "notes" else (name,)


def dump(script, stem):
    # The pinned RAM guest has od but no base64. Preserve every byte across its text console.
    for name in outputs(stem):
        script.extend([f"echo BEGIN-{name}", f"od -An -v -tx1 {name} || failed {name}", f"echo END-{name}"])


def recover(lines, name):
    start, end = f"BEGIN-{name}".encode(), f"END-{name}".encode()
    if lines.count(start) != 1 or lines.count(end) != 1 or lines.index(start) >= lines.index(end):
        raise RuntimeError(f"Missing or ambiguous presentation output: {name}")
    chunks = lines[lines.index(start) + 1:lines.index(end)]
    if not chunks or any(not line.strip() or b"\r" in line for line in chunks):
        raise ValueError(f"Empty or malformed presentation output: {name}")
    data = bytes.fromhex(b" ".join(chunks).decode("ascii"))
    if not data.startswith(b"PK\x03\x04"):
        raise ValueError(f"Missing ZIP header: {name}")
    return data


def verify_files(work: Path, fetch: bool):
    import lxml
    import pptx
    from check_pptx_extlib import DIGEST, SCHEMA, inspect, inspect_notes, inspect_tables, schemas

    validators = schemas(work, fetch)
    lines = (work / "serial.log").read_bytes().replace(b"\r\n", b"\n").split(b"\n")
    results = {}
    for stem in PRESENTATIONS:
        for name in outputs(stem):
            (work / name).write_bytes(recover(lines, name))
        path = work / f"{stem}.pptx"
        if stem == "table":
            result = inspect_tables(path, validators)
        elif stem in ("briefing", "notes"):
            result = inspect_notes(path, validators, stem == "briefing")
        else:
            result = inspect(path, validators, stem == "harvest")
        results[path.name] = result
    return {"python-pptx": pptx.__version__, "lxml": lxml.__version__, "schema": SCHEMA, "sha256": DIGEST,
            "outputs": results}
