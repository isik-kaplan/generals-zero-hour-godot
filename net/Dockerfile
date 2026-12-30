# The server for matches over the internet, one UDP port. Build in this folder and start it with compose.yml.
FROM debian:stable-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends g++ libc6-dev
COPY *.h server.cpp room.cpp match_host.cpp lockstep.cpp ticket.cpp test_lockstep.cpp test_lock.cpp /src/
COPY monocypher /src/monocypher
WORKDIR /src
# Checks for writes outside of buffers and in the standard library, addresses that cannot be guessed, no writable jump tables.
RUN gcc -O2 -fPIE -fstack-protector-strong -fstack-clash-protection -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=3 -c monocypher/*.c \
 && g++ -std=c++17 -O2 -Wall -static-pie -fPIE -pthread -fstack-protector-strong -fstack-clash-protection -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=3 -D_GLIBCXX_ASSERTIONS \
      -Wl,-z,relro,-z,now,-z,noexecstack -s -o server server.cpp room.cpp match_host.cpp lockstep.cpp ticket.cpp monocypher.o monocypher-ed25519.o \
 && g++ -std=c++17 -O2 -o test test_lockstep.cpp lockstep.cpp && ./test | tail -1 \
 && g++ -std=c++17 -O2 -pthread -o lock test_lock.cpp && ./lock
# Nothing else is in the finished image: no shell, no tools, no libraries.
FROM scratch
COPY --from=build /src/server /server
USER 65534:65534
EXPOSE 8089/udp
ENTRYPOINT ["/server"]
