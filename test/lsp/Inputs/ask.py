"""Asks sverd-lsp --check about a place: shared by the tests."""
import json, subprocess


def ask(server, path, text, kind, dirs=(), invoked=False):
    """The answer at `@@`, and the status of the analysis."""
    before = text[: text.index("@@")]
    request = {
        "path": path,
        "open": {path: text.replace("@@", "")},
        "dirs": list(dirs),
        "ask": kind,
        "invoked": invoked,
        "at": {
            "line": before.count("\n"),
            "character": len(before.split("\n")[-1].encode("utf-16-le")) // 2,
        },
    }
    run = subprocess.run([server, "--check"], input=json.dumps(request),
                         capture_output=True, text=True)
    if run.returncode:
        return None, f"status {run.returncode}\n{run.stderr[:3000]}"
    return json.loads(run.stdout), ""
