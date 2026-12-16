# Sourced by the 1.8.8 tools: locates (or prepares) the vanilla 1.8.8 reference.
#
# Sets:
#   REF188        the reference directory (default ../mcprotocol-ref/1.8.8)
#   CLASSPATH188  client-mcp.jar plus Mojang's 1.8.8 libraries
#   JAVA188, JAVAC188   a Java 8 toolchain when one is installed (the runtime
#                       1.8.8 shipped with), otherwise the default one
#
# The reference is Mojang's own client.jar, SHA-1 checked, with MCP names put on
# its classes by Remap188. A modded or recompiled 1.8.8 is not a reference: the
# "1.8.8-WTap" client, for example, replaces MathHelper's sine table.

ref188_root=$(cd "$(dirname "$0")/../.." && pwd)
REF188=${REF188:-$(cd "$ref188_root/.." && pwd)/mcprotocol-ref/1.8.8}
if [ ! -f "$REF188/client-mcp.jar" ] || [ ! -f "$REF188/libpath.txt" ]; then
    echo "1.8.8 reference missing in $REF188: run tools/physics188_ref/setup.sh" >&2
    exit 2
fi
CLASSPATH188="$REF188/client-mcp.jar:$(cat "$REF188/libpath.txt")"
ref188_home=${JAVA_HOME_188:-$(/usr/libexec/java_home -F -v 1.8 2>/dev/null || true)}
if [ -n "$ref188_home" ] && [ -x "$ref188_home/bin/javac" ]; then
    JAVA188="$ref188_home/bin/java"
    JAVAC188="$ref188_home/bin/javac"
else
    JAVA188=java
    JAVAC188=javac
fi
