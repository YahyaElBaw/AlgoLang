#!/bin/sh
# Packages and installs the Algo IDE extension globally for VS Code, Antigravity IDE, Cursor, and VSCodium.
# Uses `vsce` if available, otherwise builds a valid VSIX archive via Python 3 or `zip`.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
EXT_DIR="$ROOT/editor/vscode-algo"
PKG_JSON="$EXT_DIR/package.json"

if [ ! -f "$PKG_JSON" ]; then
    echo "error: extension manifest not found at $PKG_JSON" >&2
    exit 1
fi

extract_field() {
    sed -n "s/.*\"$1\"[[:space:]]*:[[:space:]]*\"\([^\"]*\)\".*/\1/p" "$PKG_JSON" | head -n 1
}

NAME=$(extract_field name)
VERSION=$(extract_field version)
PUBLISHER=$(extract_field publisher)
DISPLAY_NAME=$(extract_field displayName)
DESCRIPTION=$(extract_field description)
VSIX_PATH="/tmp/${NAME}-${VERSION}.vsix"

rm -f "$VSIX_PATH"

if command -v vsce >/dev/null 2>&1; then
    echo "Packaging ${NAME}-${VERSION}.vsix with vsce..."
    (cd "$EXT_DIR" && vsce package --out "$VSIX_PATH" >/dev/null)
elif command -v python3 >/dev/null 2>&1; then
    echo "Packaging ${NAME}-${VERSION}.vsix (zero-dependency Python builder)..."
    python3 - "$EXT_DIR" "$VSIX_PATH" "$NAME" "$VERSION" "$PUBLISHER" "$DISPLAY_NAME" "$DESCRIPTION" <<'PY'
import os, sys, html, zipfile

ext_dir, vsix_path, name, version, publisher, display_name, description = sys.argv[1:8]

content_types = (
    '<?xml version="1.0" encoding="utf-8"?>\n'
    '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
    '<Default Extension=".js" ContentType="application/javascript"/>'
    '<Default Extension=".json" ContentType="application/json"/>'
    '<Default Extension=".md" ContentType="text/markdown"/>'
    '<Default Extension=".png" ContentType="image/png"/>'
    '<Default Extension=".svg" ContentType="image/svg+xml"/>'
    '<Default Extension=".txt" ContentType="text/plain"/>'
    '<Default Extension=".vsixmanifest" ContentType="text/xml"/>'
    '</Types>'
)

manifest = f'''<?xml version="1.0" encoding="utf-8"?>
<PackageManifest Version="2.0.0" xmlns="http://schemas.microsoft.com/developer/vsx-schema/2011" xmlns:d="http://schemas.microsoft.com/developer/vsx-schema-design/2011">
  <Metadata>
    <Identity Language="en-US" Id="{html.escape(name)}" Version="{html.escape(version)}" Publisher="{html.escape(publisher)}" />
    <DisplayName>{html.escape(display_name)}</DisplayName>
    <Description xml:space="preserve">{html.escape(description)}</Description>
    <Tags>algo,Algo,AlgoLang,algorithmique,__ext_algo</Tags>
    <Categories>Programming Languages,Snippets</Categories>
    <GalleryFlags>Public</GalleryFlags>
    <Properties>
      <Property Id="Microsoft.VisualStudio.Code.Engine" Value="^1.80.0" />
      <Property Id="Microsoft.VisualStudio.Code.ExtensionKind" Value="workspace" />
      <Property Id="Microsoft.VisualStudio.Code.ExecutesCode" Value="true" />
      <Property Id="Microsoft.VisualStudio.Services.Content.Pricing" Value="Free" />
    </Properties>
    <License>extension/LICENSE.txt</License>
    <Icon>extension/icon.png</Icon>
  </Metadata>
  <Installation>
    <InstallationTarget Id="Microsoft.VisualStudio.Code" />
  </Installation>
  <Dependencies />
  <Assets>
    <Asset Type="Microsoft.VisualStudio.Code.Manifest" Path="extension/package.json" Addressable="true" />
    <Asset Type="Microsoft.VisualStudio.Services.Content.Details" Path="extension/readme.md" Addressable="true" />
    <Asset Type="Microsoft.VisualStudio.Services.Content.License" Path="extension/LICENSE.txt" Addressable="true" />
    <Asset Type="Microsoft.VisualStudio.Services.Icons.Default" Path="extension/icon.png" Addressable="true" />
  </Assets>
</PackageManifest>'''

with zipfile.ZipFile(vsix_path, "w", compression=zipfile.ZIP_DEFLATED) as zf:
    zf.writestr("[Content_Types].xml", content_types)
    zf.writestr("extension.vsixmanifest", manifest)
    for root, _, files in os.walk(ext_dir):
        for fname in files:
            if fname == ".vscodeignore" or fname.endswith(".vsix"):
                continue
            full = os.path.join(root, fname)
            rel = os.path.relpath(full, ext_dir).replace(os.sep, "/")
            if rel == "README.md":
                rel = "readme.md"
            elif rel == "LICENSE":
                rel = "LICENSE.txt"
            zf.write(full, f"extension/{rel}")
PY
else
    echo "error: please install Node.js (@vscode/vsce) or Python 3 to package the VSIX." >&2
    exit 1
fi

INSTALLED=0
for cli in code antigravity-ide antigravity cursor codium; do
    if command -v "$cli" >/dev/null 2>&1; then
        echo "Installing Algo extension into $cli..."
        if "$cli" --install-extension "$VSIX_PATH" --force; then
            INSTALLED=$((INSTALLED + 1))
        fi
    fi
done

rm -f "$VSIX_PATH"

if [ "$INSTALLED" -gt 0 ]; then
    echo "Algo IDE extension installed globally in $INSTALLED editor(s)."
    echo "Tip: To display the custom AL SVG icon in IDE tabs/Explorer, select File Icon Theme -> Minimal."
else
    echo "No editor CLI found on PATH (code, antigravity-ide, antigravity, cursor, codium)." >&2
    exit 1
fi
