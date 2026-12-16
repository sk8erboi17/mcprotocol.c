#!/bin/sh
# Prepares the vanilla 1.8.8 reference outside the repository:
#   client.jar      Mojang's official client, SHA-1 checked
#   mappings/       MCP 1.8.8 srg and stable_20 names
#   libpath.txt     classpath of the 1.8.8 libraries (local launcher store, or libs/)
#   client-mcp.jar  client.jar with MCP names (names only, same bytecode)
#
# Nothing from here is copied into the repository.
#   tools/physics188_ref/setup.sh [--decompile]   also writes src/ (needs vineflower.jar)
set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
ref=${REF188:-$(cd "$root/.." && pwd)/mcprotocol-ref/1.8.8}
client_sha1=0983f08be6a4e624f5d85689d1aca869ed99c738
version_sha1=690172f1227e1c1d2fa8fceadd0f578f7851a69e
store="$HOME/Library/Application Support/minecraft/libraries"
maven=https://maven.minecraftforge.net/de/oceanlabs/mcp

sha1() { shasum "$1" 2>/dev/null | cut -d' ' -f1; }
fetch() { # url file sha1-or-empty
    if [ -f "$2" ] && { [ -z "$3" ] || [ "$(sha1 "$2")" = "$3" ]; }; then return; fi
    curl -fsS "$1" -o "$2"
    if [ -n "$3" ] && [ "$(sha1 "$2")" != "$3" ]; then
        echo "setup.sh: $2 does not have the expected SHA-1" >&2
        rm -f "$2"
        exit 1
    fi
}

mkdir -p "$ref/mappings/srg" "$ref/mappings/csv" "$ref/libs"
fetch "https://piston-meta.mojang.com/v1/packages/$version_sha1/1.8.8.json" "$ref/1.8.8.json" "$version_sha1"
fetch "https://launcher.mojang.com/v1/objects/$client_sha1/client.jar" "$ref/client.jar" "$client_sha1"
if [ ! -f "$ref/mappings/srg/joined.srg" ]; then
    fetch "$maven/mcp/1.8.8/mcp-1.8.8-srg.zip" "$ref/mappings/srg.zip" ""
    unzip -oq "$ref/mappings/srg.zip" -d "$ref/mappings/srg"
fi
if [ ! -f "$ref/mappings/csv/methods.csv" ]; then
    fetch "$maven/mcp_stable/20-1.8.8/mcp_stable-20-1.8.8.zip" "$ref/mappings/csv.zip" ""
    unzip -oq "$ref/mappings/csv.zip" -d "$ref/mappings/csv"
fi

python3 -I - "$ref" "$store" <<'PY'
import hashlib, json, os, sys, urllib.request
ref, store = sys.argv[1], sys.argv[2]
def ok(path, sha1):
    return os.path.exists(path) and hashlib.sha1(open(path, 'rb').read()).hexdigest() == sha1
paths = []
for lib in json.load(open(ref + '/1.8.8.json'))['libraries']:
    allowed = 'rules' not in lib
    for rule in lib.get('rules', []):
        if 'os' not in rule or rule['os'].get('name') == 'osx':
            allowed = rule['action'] == 'allow'
    artifact = lib.get('downloads', {}).get('artifact')
    if not allowed or not artifact:
        continue
    local = os.path.join(store, artifact['path'])
    if not ok(local, artifact['sha1']):
        local = os.path.join(ref, 'libs', os.path.basename(artifact['path']))
        if not ok(local, artifact['sha1']):
            data = urllib.request.urlopen(artifact['url']).read()
            if hashlib.sha1(data).hexdigest() != artifact['sha1']:
                sys.exit('bad SHA-1 for ' + artifact['url'])
            open(local, 'wb').write(data)
    paths.append(local)
open(ref + '/libpath.txt', 'w').write(':'.join(paths))
PY

# ASM comes from any recent launcher library store entry.
asm=""
for module in asm asm-commons asm-tree; do
    jar=$(find "$store/org/ow2/asm/$module" -name "$module-9*.jar" 2>/dev/null | sort | tail -1)
    if [ -z "$jar" ]; then
        echo "setup.sh: $module 9.x not found in $store" >&2
        exit 2
    fi
    asm="$asm:$jar"
done
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
javac -nowarn -d "$build" -cp "${asm#:}" "$here/Remap188.java" 2>/dev/null
java -cp "$build$asm" Remap188 "$ref/client.jar" "$ref/mappings/srg/joined.srg" \
    "$ref/mappings/csv/methods.csv" "$ref/mappings/csv/fields.csv" "$ref/client-mcp.jar"

if [ "${1:-}" = "--decompile" ]; then
    rm -rf "$ref/src"
    mkdir "$ref/src"
    java -jar "$ref/../vineflower.jar" -log=ERROR --only=net/minecraft "$ref/client-mcp.jar" "$ref/src"
fi
echo "1.8.8 reference ready in $ref"
