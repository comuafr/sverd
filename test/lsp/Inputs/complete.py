"""Asks sverd-lsp what it offers in each situation of a file.

Situations are separated by lines `// ---- <title>`; the cursor is `@@`.
`//+ a b` are names that must be offered, `//- a b` names that must not,
`//= a b` the whole list in order, `//? a text` a
text that the documentation of a name must have, and the text before the first situation
is put before each."""
import json, os, re, subprocess, sys

server, path = sys.argv[1], os.path.abspath(sys.argv[2])
parts = re.split(r"(?m)^// ---- (.*)\n", open(path).read())
common = parts[0]
failed = 0
for title, text in zip(parts[1::2], parts[2::2]):
    wanted = re.findall(r"(?m)^//([+=?-])(.*)\n?", text)
    text = common + re.sub(r"(?m)^//[+=?-].*\n?", "", text)
    assert text.count("@@") == 1 and wanted, title
    before = text[: text.index("@@")]
    request = {
        "path": path,
        "open": {path: text.replace("@@", "")},
        "dirs": sys.argv[3:],
        "complete": {
            "line": before.count("\n"),
            "character": len(before.split("\n")[-1].encode("utf-16-le")) // 2,
        },
    }
    run = subprocess.run([server, "--check"], input=json.dumps(request),
                         capture_output=True, text=True)
    if run.returncode:
        print(f"{title}: status {run.returncode}\n{run.stderr[:3000]}")
        failed += 1
        continue
    items = sorted(json.loads(run.stdout), key=lambda i: i["sortText"])
    names = [i["label"] for i in items]
    for kind, words in wanted:
        if kind == "?":
            name, wants = words.split(None, 1)
            doc = [i.get("documentation", {}).get("value", "")
                   for i in items if i["label"] == name]
            if not doc or wants not in doc[0]:
                print(f"{title}: '{wants}' is not in {doc} of {name}")
                failed += 1
            continue
        words = words.split()
        if kind == "=" and names != words:
            print(f"{title}: expected exactly {words}, got {names[:40]}")
        elif kind == "+" and set(words) - set(names):
            print(f"{title}: missing {set(words) - set(names)} in {names[:40]}")
        elif kind == "-" and set(words) & set(names):
            print(f"{title}: should not offer {set(words) & set(names)}")
        else:
            continue
        failed += 1
sys.exit(1 if failed else 0)
