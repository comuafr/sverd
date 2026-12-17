#!/usr/bin/env python3
"""Writes the extension of VS Code as a .vsix file, which
`code --install-extension sverd.vsix` installs.

  package_vscode.py <editors/vscode> <sverd.vsix> <version>

The version is that of Sverd, three numbers: the one of package.json is not
used.
A .vsix is a zip: the extension under `extension/`, and two files that say
what it is. Nothing is compiled and no package is needed. The same files give
the same bytes."""
import json
import os
import sys
import zipfile
from xml.sax.saxutils import escape, quoteattr

TYPES = {
    ".json": "application/json",
    ".js": "application/javascript",
    ".md": "text/markdown",
    ".txt": "text/plain",
    ".vsixmanifest": "text/xml",
}


def manifest(p):
    properties = {
        "Microsoft.VisualStudio.Code.Engine": p["engines"]["vscode"],
        "Microsoft.VisualStudio.Code.ExtensionDependencies": "",
        "Microsoft.VisualStudio.Code.ExtensionPack": "",
        "Microsoft.VisualStudio.Code.ExtensionKind": "workspace",
        "Microsoft.VisualStudio.Code.LocalizedLanguages": "",
        "Microsoft.VisualStudio.Code.ExecutesCode": "true",
        "Microsoft.VisualStudio.Services.Links.Source": p["repository"]["url"],
    }
    tags = ",".join(
        ["sverd"] + ["__ext_" + e.lstrip(".") for l in p["contributes"]["languages"] for e in l["extensions"]]
    )
    return f"""<?xml version="1.0" encoding="utf-8"?>
<PackageManifest Version="2.0.0" xmlns="http://schemas.microsoft.com/developer/vsx-schema/2011" xmlns:d="http://schemas.microsoft.com/developer/vsx-schema-design/2011">
  <Metadata>
    <Identity Language="en-US" Id={quoteattr(p["name"])} Version={quoteattr(p["version"])} Publisher={quoteattr(p["publisher"])}/>
    <DisplayName>{escape(p["displayName"])}</DisplayName>
    <Description xml:space="preserve">{escape(p["description"])}</Description>
    <Tags>{escape(tags)}</Tags>
    <Categories>{escape(",".join(p["categories"]))}</Categories>
    <GalleryFlags>Public</GalleryFlags>
    <Properties>
{chr(10).join(f"      <Property Id={quoteattr(k)} Value={quoteattr(v)}/>" for k, v in properties.items())}
    </Properties>
    <License>extension/LICENSE.txt</License>
  </Metadata>
  <Installation>
    <InstallationTarget Id="Microsoft.VisualStudio.Code"/>
  </Installation>
  <Dependencies/>
  <Assets>
    <Asset Type="Microsoft.VisualStudio.Code.Manifest" Path="extension/package.json" Addressable="true"/>
    <Asset Type="Microsoft.VisualStudio.Services.Content.License" Path="extension/LICENSE.txt" Addressable="true"/>
  </Assets>
</PackageManifest>
"""


def main():
    source, out, version = sys.argv[1:]
    with open(os.path.join(source, "package.json"), encoding="utf-8") as f:
        package = json.load(f)
    package["version"] = version
    files = {}
    for top, dirs, names in os.walk(source):
        dirs.sort()
        for name in sorted(names):
            path = os.path.join(top, name)
            with open(path, "rb") as f:
                files["extension/" + os.path.relpath(path, source).replace(os.sep, "/")] = f.read()
    files["extension/package.json"] = (json.dumps(package, indent=2, ensure_ascii=False) + "\n").encode()
    here = os.path.dirname(os.path.abspath(__file__))
    with open(os.path.join(here, "..", "LICENSE"), "rb") as f:
        files["extension/LICENSE.txt"] = f.read()
    types = "".join(
        f'<Default Extension="{e}" ContentType="{TYPES[e]}"/>'
        for e in sorted({os.path.splitext(n)[1] for n in files} | {".vsixmanifest"})
    )
    files = {
        "extension.vsixmanifest": manifest(package).encode(),
        "[Content_Types].xml": (
            '<?xml version="1.0" encoding="utf-8"?>\n'
            '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">' + types + "</Types>\n"
        ).encode(),
        **files,
    }
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for name, data in files.items():
            info = zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            z.writestr(info, data)


main()
