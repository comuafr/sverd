"""Asks sverd-lsp for the help of a call and for what a name is.

Situations as in complete.txt. `//( label` is the signature shown and `//^
param` the argument the cursor is in, `//* text` what is said of it; `//! text` is in what is shown over the
name; `//> file:text` is a line of the place the name is declared at."""
import os, re, sys
from urllib.parse import unquote, urlparse
from ask import ask

server, path = sys.argv[1], os.path.abspath(sys.argv[2])
parts = re.split(r"(?m)^// ---- (.*)\n", open(path).read())
failed = 0


def fail(title, message):
    global failed
    failed += 1
    print(f"{title}: {message}")


for title, text in zip(parts[1::2], parts[2::2]):
    wanted = re.findall(r"(?m)^//([(^!>*]) ?(.*)\n?", text)
    text = parts[0] + re.sub(r"(?m)^//[(^!>*].*\n?", "", text)
    assert text.count("@@") == 1 and wanted, title
    for kind, want in wanted:
        what = {"(": "signatureHelp", "^": "signatureHelp",
                "*": "signatureHelp", "!": "hover",
                ">": "definition"}[kind]
        answer, error = ask(server, path, text, what, sys.argv[3:])
        if error:
            fail(title, error)
        elif kind in "(^*":
            if not answer:
                if want != "none":
                    fail(title, "no signature")
                continue
            shown = answer["signatures"][answer["activeSignature"]]
            if kind == "*":
                says = shown["parameters"][answer["activeParameter"]].get(
                    "documentation", {}).get("value", "")
                if says != want:
                    fail(title, f"expected '{want}' of the argument, got '{says}'")
                continue
            if kind == "(" and shown["label"] != want:
                fail(title, f"expected '{want}', got {shown['label']}")
            at = answer["activeParameter"]
            labels = [p["label"] for p in shown["parameters"]] + ["none"]
            if kind == "^" and labels[min(at, len(labels) - 1)] != want:
                fail(title, f"expected the argument '{want}', got {at} of {labels}")
        elif kind == "!":
            if (want == "none") != (not answer["text"]) or (
                    want != "none" and want not in answer["text"]):
                fail(title, f"'{want}' is not in {answer['text']!r}")
        else:
            places = []
            for p in answer["places"]:
                file = unquote(urlparse(p["uri"]).path)
                source = open(file).read() if file != path else text
                line = source.split("\n")[p["range"]["start"]["line"]]
                places.append(f"{os.path.basename(file)}:{line.strip()}")
            if want not in places and not (want == "none" and not places):
                fail(title, f"expected {want}, got {places}")
sys.exit(1 if failed else 0)
