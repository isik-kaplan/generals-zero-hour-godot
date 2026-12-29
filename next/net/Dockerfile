# The server for matches over the internet, one UDP port. Build in this folder:
#   docker build -t coldwake-server . && docker run -d --restart unless-stopped -p 8089:8089/udp coldwake-server
FROM debian:stable-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends g++ libc6-dev
COPY *.h server.cpp room.cpp match_host.cpp lockstep.cpp test_lockstep.cpp /src/
WORKDIR /src
RUN g++ -std=c++17 -O2 -Wall -static -pthread -o server server.cpp room.cpp match_host.cpp lockstep.cpp \
 && g++ -std=c++17 -O2 -o test test_lockstep.cpp lockstep.cpp && ./test | tail -1
FROM scratch
COPY --from=build /src/server /server
USER 65534
EXPOSE 8089/udp
ENTRYPOINT ["/server"]
