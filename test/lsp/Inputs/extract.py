# Functions taken out of the programs of a file, through the server.
#
#   extract.py <sverd-lsp> <cases> <directory> [--write]
#
# A case starts with `=== <title>` and holds a program where `⟦ ⟧` are around
# what is selected; `--- <name>` starts another file it imports. It ends with
# `>>> <why it is refused>`, or with `>>>` and the program wanted. --write
# writes what the server answers into the file of cases: to be read then.
import json, os, re, subprocess, sys

server, cases, work = sys.argv[1:4]


def place(text, at):
    before = text[:at]
    return {"line": before.count("\n"), "character": at - before.rfind("\n") - 1}


def offset(text, at):
    lines = text.split("\n")
    return sum(len(l) + 1 for l in lines[: at["line"]]) + at["character"]


def ask(root, text, begin, end):
    uri = "file://" + os.path.join(root, "main.sverd")
    sent = [
        {"id": 0, "method": "initialize",
         "params": {"processId": 1, "rootUri": "file://" + root, "capabilities": {}}},
        {"method": "textDocument/didOpen",
         "params": {"textDocument": {"uri": uri, "languageId": "sverd",
                                     "version": 1, "text": text}}},
        {"id": 1, "method": "textDocument/codeAction",
         "params": {"textDocument": {"uri": uri},
                    "range": {"start": place(text, begin), "end": place(text, end)},
                    "context": {"diagnostics": [], "only": ["refactor.extract"]}}},
        {"id": 2, "method": "shutdown"}, {"method": "exit"}]
    sent = "\n// -----\n".join(json.dumps(dict(m, jsonrpc="2.0")) for m in sent)
    out = subprocess.run([server, "--lit-test"], input=sent, text=True,
                         capture_output=True).stdout
    decoder = json.JSONDecoder()
    for start in re.finditer(r"^\{", out, re.M):
        message = decoder.raw_decode(out, start.start())[0]
        if message.get("id") == 1:
            return message["result"][0]


bad = 0
head, *rest = open(cases).read().split("\n=== ")
answers = [head]
for number, case in enumerate(rest, 1):
    title, rest = case.split("\n", 1)
    body, _, wanted = ("\n" + rest).partition("\n>>>")
    wanted = wanted.strip("\n")
    root = os.path.realpath(os.path.join(work, str(number)))
    os.makedirs(root, exist_ok=True)
    text, *others = body[1:].split("\n--- ")
    for other in others:
        name, other = other.split("\n", 1)
        open(os.path.join(root, name), "w").write(other + "\n")
    begin, end = text.index("⟦"), text.index("⟧") - 1
    text = text.replace("⟦", "").replace("⟧", "")
    action = ask(root, text, begin, end)
    if "disabled" in action:
        got = " " + action["disabled"]["reason"]
    else:
        new = text
        (edits,) = action["edit"]["changes"].values()
        for e in sorted(edits, key=lambda e: -offset(text, e["range"]["start"])):
            new = (new[: offset(text, e["range"]["start"])] + e["newText"]
                   + new[offset(text, e["range"]["end"]):])
        got = new.strip("\n")
        if not new[offset(new, action["data"]["name"]):].startswith("extracted"):
            bad += 1
            print(f"case {number} ({title}): the name is not where it is said")
    answers.append(f"{title}{body}\n>>>" + (got if got[0] == " " else "\n" + got))
    if got.strip() != wanted.strip():
        bad += 1
        print(f"case {number} ({title}): expected\n{wanted}\ngot\n{got}\n")
if sys.argv[4:] == ["--write"]:
    open(cases, "w").write("\n=== ".join(answers) + "\n")
print("failed" if bad else "every function is right")
sys.exit(bool(bad) and sys.argv[4:] != ["--write"])
