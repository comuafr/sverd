"""Every argument of a public function of the library is documented, in a line
`- `name`: ...` of its comment, which the editors show while a call is
written. The first one of a free function is what it works on: its sentence
says it. An overload without a comment has that of the others."""
import re, sys

INTERNAL = re.compile(r"__|sverd_|fmt_|float_|map_|deque_|(format_spec|print_bytes|"
                      r"is_space_byte|parse_signed|parse_unsigned|"
                      r"parse_digits|utf8_error_at|operator.*|drop)$")


def functions(text, library):
    """(line, where, name, parameters, the lines of the comment) of each."""
    lines, where, comment = text.split("\n"), "", []
    for at, line in enumerate(lines):
        if line.lstrip().startswith("///"):
            comment.append(line.strip())
            continue
        here, comment = comment, []
        if m := re.match(r'(pub concept \w+|impl(?:<.*?>)? \w+|extern "\w+")'
                         r"[^;]* \{$", line):
            # What an impl gives for a concept is documented by the concept.
            skip = " for " in line or line.startswith("extern")
            where = "skip" if skip else m[1].split()[-1]
        elif line == "}":
            where = ""
        m = re.match(r"\s*((?:pub )?)(?:\[\[\w+\]\] )*(?:const )?fn "
                     r"(\w+)(?:<[^()]*>)?\(", line)
        if not m or where == "skip" or INTERNAL.match(m[2]):
            continue
        if library and not m[1] and not where:
            continue
        depth, end = 1, m.end()
        while depth:
            depth += {"(": 1, ")": -1}.get(line[end], 0)
            end += 1
        rest = re.sub(r"\[\[\w+\]\] ", "", line[m.end():end - 1])
        names = re.findall(r"(?:^|, )(\w+): ", re.sub(r"<[^<>]*>", "", rest))
        yield at, where, m[2], names, here


def missing(text, library):
    said, wanted = {}, {}
    for at, where, name, names, comment in functions(text, library):
        key = (where, name)
        said.setdefault(key, set()).update(
            m[1] for c in comment if (m := re.match(r"/// - `(\w+)`: \S", c)))
        for n in names if where else names[1:]:
            wanted.setdefault(key, {}).setdefault(n, at + 1)
    for key, names in wanted.items():
        for n, at in names.items():
            if n not in said[key]:
                yield at, "::".join(filter(None, key)), n


if __name__ == "__main__":
    failed = False
    for path in sys.argv[1:]:
        found = open(path).read()
        for at, name, argument in missing(found, "/std/" in path):
            print(f"{path}:{at}: {name}: nothing said of `{argument}`")
            failed = True
    sys.exit(failed)
