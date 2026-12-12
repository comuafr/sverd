#!/usr/bin/env python3
"""Turns the xunit file of a lit run into the test report of the repository.

    lit-23 -q test --xunit-xml-output results.xml
    test/report.py results.xml out/ --commit <sha> --date <date> --llvm <ver>

Writes out/tests.svg (the table the README shows) and out/README.md (the
same table, then the failing tests with their output).
"""
import argparse
import html
import os
import sys
import xml.etree.ElementTree as ET

# In the order of the pipeline, then the torture suite.
GROUPS = [
    ("parse", "Syntaxe (--emit-ast)"),
    ("sema", "Sémantique (--verify)"),
    ("hir", "HIR (--emit-hir)"),
    ("codegen", "LLVM IR (--emit-llvm)"),
    ("exec", "Exécution"),
    ("modules", "Modules"),
    ("driver", "Pilote et --build-dir"),
    ("torture/execute", "Torture : exécution, 7 jeux d'options"),
    ("torture/modules", "Torture : modules, avec --build-dir"),
    ("torture/panic", "Torture : panics attendus"),
    ("torture/reject", "Torture : programmes refusés"),
]


def read(path):
    """Per group: [passed, failed, skipped]; and the failures."""
    counts, failures = {}, []
    for case in ET.parse(path).getroot().iter("testcase"):
        group = case.get("classname", "").split(".", 1)[-1]
        # A test in a sub-directory of a known group counts with it.
        while group and group not in dict(GROUPS) and "/" in group:
            group = group.rsplit("/", 1)[0]
        row = counts.setdefault(group, [0, 0, 0])
        failure = case.find("failure")
        if failure is not None:
            row[1] += 1
            failures.append((group, case.get("name"), failure.text or ""))
        elif case.find("skipped") is not None:
            row[2] += 1
        else:
            row[0] += 1
    return counts, failures


def rows(counts):
    known = [(label, counts[key]) for key, label in GROUPS if key in counts]
    other = [(key, row) for key, row in sorted(counts.items())
             if key not in dict(GROUPS)]
    return known + other


def svg(table, total, meta):
    width, line, top = 640, 26, 78
    height = top + line * (len(table) + 1) + 46
    ok = total[1] == 0
    colour = "#1a7f37" if ok else "#cf222e"
    verdict = ("%d tests, tous passent" % total[0] if ok else
               "%d échec%s sur %d tests" %
               (total[1], "s" if total[1] > 1 else "", total[0] + total[1]))
    out = [
        '<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" '
        'viewBox="0 0 %d %d" role="img" aria-label="%s">' %
        (width, height, width, height, html.escape(verdict)),
        '<rect x="0.5" y="0.5" width="%d" height="%d" rx="8" fill="#ffffff" '
        'stroke="#d0d7de"/>' % (width - 1, height - 1),
        '<g font-family="-apple-system,Segoe UI,Helvetica,Arial,sans-serif" '
        'font-size="13" fill="#1f2328">',
        '<circle cx="26" cy="29" r="7" fill="%s"/>' % colour,
        '<text x="42" y="34" font-size="16" font-weight="600">%s</text>' %
        html.escape(verdict),
        '<text x="20" y="62" fill="#59636e" font-weight="600">Suite</text>',
        '<text x="470" y="62" fill="#59636e" font-weight="600" '
        'text-anchor="end">Passent</text>',
        '<text x="560" y="62" fill="#59636e" font-weight="600" '
        'text-anchor="end">Échouent</text>',
        '<line x1="20" y1="70" x2="%d" y2="70" stroke="#d0d7de"/>' %
        (width - 20),
    ]
    y = top + 14
    for label, (passed, failed, _) in table + [("Total", total)]:
        bold = ' font-weight="600"' if label == "Total" else ""
        if label == "Total":
            out.append('<line x1="20" y1="%d" x2="%d" y2="%d" '
                       'stroke="#d0d7de"/>' % (y - 18, width - 20, y - 18))
        out.append('<text x="20" y="%d"%s>%s</text>' %
                   (y, bold, html.escape(label)))
        out.append('<text x="470" y="%d" text-anchor="end"%s>%d</text>' %
                   (y, bold, passed))
        out.append('<text x="560" y="%d" text-anchor="end" fill="%s"%s>%d'
                   '</text>' % (y, "#cf222e" if failed else "#59636e", bold,
                                failed))
        if failed:
            out.append('<circle cx="%d" cy="%d" r="4" fill="#cf222e"/>' %
                       (width - 40, y - 4))
        y += line
    out.append('<text x="20" y="%d" fill="#59636e" font-size="12">%s</text>' %
               (height - 16, html.escape(meta)))
    out.append("</g></svg>")
    return "\n".join(out) + "\n"


def markdown(table, total, failures, meta):
    out = ["# Rapport de tests de Sverd", "", meta, "",
           "| Suite | Passent | Échouent |", "|---|---:|---:|"]
    for label, (passed, failed, _) in table:
        out.append("| %s | %d | %d |" % (label, passed, failed))
    out.append("| **Total** | **%d** | **%d** |" % (total[0], total[1]))
    if failures:
        out += ["", "## Échecs", ""]
        for group, name, text in failures:
            text = text.strip()
            if len(text) > 4000:
                text = text[:4000] + "\n[...]"
            out += ["<details><summary><code>%s/%s</code></summary>" %
                    (group, name), "", "```", text.replace("```", "'''"),
                    "```", "", "</details>", ""]
    return "\n".join(out) + "\n"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("xunit")
    parser.add_argument("out")
    parser.add_argument("--commit", default="")
    parser.add_argument("--date", default="")
    parser.add_argument("--llvm", default="")
    args = parser.parse_args()

    counts, failures = read(args.xunit)
    table = rows(counts)
    total = [sum(row[i] for _, row in table) for i in range(3)]
    meta = " · ".join(part for part in [
        "commit " + args.commit[:7] if args.commit else "",
        args.date,
        "LLVM " + args.llvm if args.llvm else "",
    ] if part)

    os.makedirs(args.out, exist_ok=True)
    with open(os.path.join(args.out, "tests.svg"), "w") as f:
        f.write(svg(table, total, meta))
    report = markdown(table, total, failures, meta)
    with open(os.path.join(args.out, "README.md"), "w") as f:
        f.write(report)
    sys.stdout.write(report)
    return 0


if __name__ == "__main__":
    sys.exit(main())
