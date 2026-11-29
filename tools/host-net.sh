#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds the TLS library and client for the desktop and tests them against two local servers.
#   wsl -d Ubuntu -- bash tools/host-net.sh
set -euo pipefail
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
W="${HOST_WORK:-$HOME/furry5zx-host}/net"
T="$PROJ/ps5/third_party/mbedtls"
mkdir -p "$W/obj" "$W/www" "$W/tls"
MB=(-DMBEDTLS_CONFIG_FILE='"ps5sx2_mbedtls_config.h"' -I"$T/port" -I"$T/include" -I"$T/library")
if [[ ! -f $W/libmbed.a ]]; then
    while read -r f; do clang -O2 -w "${MB[@]}" -c "$T/library/$f" -o "$W/obj/${f%.c}.o"; done < <(tr -d '\r' < "$T/files.txt")
    clang -O2 -w "${MB[@]}" -c "$T/port/ps5sx2_mbedtls_platform.c" -o "$W/obj/platform.o"
    ar rcs "$W/libmbed.a" "$W"/obj/*.o
fi
clang++ -std=c++20 -O1 -fno-exceptions -fno-rtti -w "${MB[@]}" -I"$PROJ/ps5/net" -c "$PROJ/ps5/net/fe_https.cpp" -o "$W/fe_https.o"
clang++ -std=c++20 -O1 -fno-exceptions -fno-rtti -Wall -Wextra -DNET_HOST -I"$PROJ/ps5/net" -c "$PROJ/ps5/net/net.cpp" -o "$W/net.o"
clang -g -O1 -Wall -Wextra -c "$PROJ/ps5/net/fetch.c" -o "$W/fetch.o"
clang -g -O1 -Wall -Wextra -c "$PROJ/tests/net_check.c" -o "$W/net_check.o"
clang++ "$W/net_check.o" "$W/fetch.o" "$W/net.o" "$W/fe_https.o" "$W/libmbed.a" -lpthread -o "$W/net_check"

# a test authority with a server certificate for localhost, and a stranger nobody vouches for
cd "$W/tls"
openssl req -x509 -newkey rsa:2048 -nodes -keyout ca.key -out ca.pem -days 2 -subj "/CN=Furry5ZX test CA" 2>/dev/null
openssl req -newkey rsa:2048 -nodes -keyout server.key -out server.csr -subj "/CN=localhost" 2>/dev/null
printf 'subjectAltName=DNS:localhost\n' > san.cnf
openssl x509 -req -in server.csr -CA ca.pem -CAkey ca.key -CAcreateserial -out server.pem -days 2 -extfile san.cnf 2>/dev/null
openssl req -x509 -newkey rsa:2048 -nodes -keyout stranger.key -out stranger.pem -days 2 -subj "/CN=localhost" \
    -addext "subjectAltName=DNS:localhost" 2>/dev/null
python3 -I -c 'import sys; open(sys.argv[1], "wb").write(bytes((i * 7) & 255 for i in range(100000)))' "$W/www/file.bin"
cat > "$W/serve.py" <<'PY'
import functools, http.server, ssl, sys
port, cert, key, folder = int(sys.argv[1]), sys.argv[2], sys.argv[3], sys.argv[4]
class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *a): pass
server = http.server.ThreadingHTTPServer(("127.0.0.1", port), functools.partial(Quiet, directory=folder))
server.handle_error = lambda *a: None
context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
context.load_cert_chain(cert, key)
server.socket = context.wrap_socket(server.socket, server_side=True)
server.serve_forever()
PY
python3 -I "$W/serve.py" 18443 server.pem server.key "$W/www" & good=$!
python3 -I "$W/serve.py" 18444 stranger.pem stranger.key "$W/www" & bad=$!
trap 'kill $good $bad 2>/dev/null' EXIT
sleep 1
"$W/net_check" 18443 18444 "$W/tls/ca.pem"
