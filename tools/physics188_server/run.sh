#!/bin/sh
# A vanilla 1.8.8 server for trying the client: the one inside the client jar, in
# offline mode, on 127.0.0.1 only. Commands on standard input; "stop" ends it.
#
#   tools/physics188_server/run.sh DIRECTORY [PORT [flat|default [SEED [survival|creative]]]]
set -eu

[ $# -ge 1 ] || { sed -n '2,5p' "$0" >&2; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
. "$here/../physics188_ref/env.sh"
mkdir -p "$1" "$here/build"
dir=$(cd "$1" && pwd)
shift
"$JAVAC188" -nowarn -encoding UTF-8 -cp "$CLASSPATH188" -d "$here/build" "$here/LocalServer.java"
cd "$dir" # logs/ and world/
exec "$JAVA188" -Djava.awt.headless=true -Xmx1G -cp "$here/build:$CLASSPATH188" LocalServer "$dir" "${@:-25580}"
