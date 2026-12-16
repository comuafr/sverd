# Renames in the programs of a file, through the server.
#
#   rename.py <sverd-lsp> <cases> <directory>
#
# A case starts with `=== <new name>`, and holds files, `--- <name>`. The
# cursor is `@@` in one of them. It ends with `>>> <what is refused>`, or with
# `>>> ok`: then each name that is to change is written `⟦name⟧` in the
# files. A name with no such mark must not change.
import json, os, re, subprocess, sys

server, cases, work = sys.argv[1:]


def ask(root, files, name, at, new):
    uri = lambda n: "file://" + os.path.join(root, n)
    sent = [
        {"id": 0, "method": "initialize",
         "params": {"processId": 1, "rootUri": "file://" + root, "capabilities": {}}},
        {"method": "textDocument/didOpen",
         "params": {"textDocument": {"uri": uri(name), "languageId": "sverd",
                                     "version": 1, "text": files[name]}}},
    ]
    place = {"textDocument": {"uri": uri(name)}, "position": at}
    sent.append({"id": 1, "method": "textDocument/references",
                 "params": dict(place, context={"includeDeclaration": True})})
    sent.append({"id": 2, "method": "textDocument/prepareRename", "params": place})
    sent.append({"id": 3, "method": "textDocument/rename",
                 "params": dict(place, newName=new)})
    sent += [{"id": 4, "method": "shutdown"}, {"method": "exit"}]
    text = "\n// -----\n".join(json.dumps(dict(m, jsonrpc="2.0")) for m in sent)
    out = subprocess.run([server, "--lit-test"], input=text, text=True,
                         capture_output=True).stdout
    answers, decoder = {}, json.JSONDecoder()
    for start in re.finditer(r"^\{", out, re.M):
        message = decoder.raw_decode(out, start.start())[0]
        if "id" in message:
            answers[message["id"]] = message
    return answers


def offset(text, at):
    lines = text.split("\n")
    return sum(len(l) + 1 for l in lines[: at["line"]]) + at["character"]


bad = 0
for number, case in enumerate(open(cases).read().split("\n=== ")[1:], 1):
    new, rest = case.split("\n", 1)
    body, _, wanted = rest.rpartition("\n>>> ")
    wanted = wanted.split("\n")[0].strip()
    root = os.path.realpath(os.path.join(work, str(number)))
    files, marks, cursor = {}, set(), None
    for part in ("\n" + body).split("\n--- ")[1:]:
        name, text = part.split("\n", 1)
        clean = ""
        for piece in re.split(r"(⟦|⟧|@@)", text):
            if piece == "⟦":
                marks.add((name, len(clean)))
            elif piece == "@@":
                cursor = (name, len(clean))
            elif piece != "⟧":
                clean += piece
        files[name] = clean
        path = os.path.join(root, name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, "w").write(clean)
    name, at = cursor
    before = files[name][:at]
    place = {"line": before.count("\n"), "character": at - before.rfind("\n") - 1}
    answers = ask(root, files, name, place, new)
    where = f"case {number} ({new})"
    error = answers[3].get("error", {}).get("message")
    if wanted != "ok":
        if not error or wanted not in error:
            bad += 1
            print(f"{where}: expected '{wanted}', got {error or answers[3]['result']}")
        continue
    if error:
        bad += 1
        print(f"{where}: refused: {error}")
        continue
    if "result" not in answers[2] or "placeholder" not in answers[2]["result"]:
        bad += 1
        print(f"{where}: prepareRename says {answers[2]}")
    strip = lambda u: os.path.relpath(u[len("file://"):], root)
    changed = {(strip(u), offset(files[strip(u)], e["range"]["start"]))
               for u, es in answers[3]["result"]["changes"].items() for e in es}
    used = {(strip(l["uri"]), offset(files[strip(l["uri"])], l["range"]["start"]))
            for l in answers[1]["result"]}
    for what, got in (("renamed", changed), ("references", used)):
        for n, o in sorted(got ^ marks):
            bad += 1
            line = files[n][:o].count("\n") + 1
            print(f"{where}: {what}: {'not expected' if (n, o) in got else 'missing'}"
                  f" {n}:{line}: {files[n].splitlines()[line - 1].strip()}")
print("failed" if bad else "every rename is right")
