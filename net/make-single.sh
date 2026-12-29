#!/bin/bash
# Writes the server's Dockerfile with its source inside, for Coolify without a repository: out/coldwake-server.Dockerfile
cd "$HOME/zh-engine/net"; O=../out/coldwake-server.Dockerfile
P=$(tar cz lockstep.h match_host.h room.h udp.h server.cpp room.cpp match_host.cpp lockstep.cpp test_lockstep.cpp | base64 | tr -d '\n')
{ echo '# Coldwake match server (GPL-3.0-or-later), one UDP port: 8089'; echo 'FROM debian:stable-slim AS build'
  echo 'RUN apt-get update && apt-get install -y --no-install-recommends g++ libc6-dev'; echo 'WORKDIR /src'
  echo "$P" | fold -w 4000 | while read -r l || [ -n "$l" ]; do echo "RUN echo '$l' >> /src.b64"; done
  echo 'RUN base64 -d /src.b64 | tar xz \'; echo ' && g++ -std=c++17 -O2 -static -pthread -o server server.cpp room.cpp match_host.cpp lockstep.cpp \'
  echo ' && g++ -std=c++17 -O2 -o test test_lockstep.cpp lockstep.cpp && ./test | tail -1'
  printf 'FROM scratch\nCOPY --from=build /src/server /server\nUSER 65534\nEXPOSE 8089/udp\nENTRYPOINT ["/server"]\n'; } > $O
wc -c $O
