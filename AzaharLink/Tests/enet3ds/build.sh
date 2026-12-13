#!/bin/bash
# Builds room_integration and enet_path_test against the plugin's own ENet platform layer (Sources/enet/enet_3ds.c) instead
# of ENet's unix.c, with a shim for the one libctru call it makes. That file carries the SO_RCVBUF negotiation, the soc counters
# and the timing of every soc call, and nothing else runs it off the console. (The receive that is left out when the socket was
# found empty and a poll follows is ENet's own, ENetHost::azlSkipEmptyRecv: enet_path_test checks it against this layer too.)
# Run inside the build container (Linux, g++), from anywhere:
#   bash Tests/enet3ds/build.sh && /tmp/azl_e3ds/room_integration_3ds --tx-queue && /tmp/azl_e3ds/enet_path_test_3ds && /tmp/azl_e3ds/soc_send_test_3ds
# (soc_send_test, the count of the datagrams handed to the socket, needs this layer and nothing else: Tests/run.sh builds it too, with the sanitizers, and runs it.)
# (1.1.5: and dlp_real_room_probe's scenes I6 and I6t, which need a room: Tests/integration.sh runs /tmp/azl_e3ds/dlp_real_room_probe_3ds <room> <port> I6 I6t.)
set -e
cd "$(dirname "$0")/../.."
OUT=${OUT:-/tmp/azl_e3ds}
mkdir -p "$OUT"
CFLAGS="-O1 -g -IIncludes -ITests/enet3ds/shim -DHAS_FCNTL=1 -DHAS_POLL=1 -DHAS_SOCKLEN_T=1 -DHAS_GETADDRINFO=1 -DHAS_GETNAMEINFO=1 -DHAS_INET_PTON=1 -DHAS_INET_NTOP=1 -DHAS_MSGHDR_FLAGS=1 -w"
for f in callbacks compress host list packet peer protocol; do
  gcc $CFLAGS -c Sources/enet/$f.c -o "$OUT/enet_$f.o"
done
gcc $CFLAGS -c Sources/enet/enet_3ds.c -o "$OUT/enet_3ds.o"
CORE="Sources/azl/crypto.cpp Sources/azl/log.cpp Sources/azl/platform.cpp Sources/azl/room_proto.cpp
      Sources/azl/uds_frames.cpp Sources/azl/uds_engine.cpp Sources/azl/room_client.cpp
      Sources/azl/ndm_hle.cpp"
g++ -std=c++17 -O1 -g -w -DAZL_E3DS=1 -IIncludes -pthread Tests/room_integration.cpp $CORE "$OUT"/enet_*.o -o "$OUT/room_integration_3ds"
# the data path of the ENet client (what a service call reads, when the acknowledgements go, the counters) against the same layer; the link wraps
# the three socket calls and the clock the way Tests/run.sh does for the PC's layer
g++ -std=c++17 -O1 -g -w -DAZL_E3DS=1 -IIncludes -pthread Tests/enet_path_test.cpp $CORE "$OUT"/enet_*.o -Wl,--wrap=enet_socket_receive -Wl,--wrap=enet_socket_send -Wl,--wrap=enet_socket_wait -Wl,--wrap=enet_time_get -o "$OUT/enet_path_test_3ds"
# the count of the datagrams handed to the socket (azl/stats.hpp, soc_send_*): enet_socket_send of this layer called by hand; the link wraps the socket calls
# under it (the test decides what the socket answers) and the layer's two hooks (the test sees what they are told)
g++ -std=c++17 -O1 -g -w -DAZL_E3DS=1 -IIncludes -pthread Tests/soc_send_test.cpp Sources/azl/log.cpp Sources/azl/platform.cpp "$OUT/enet_3ds.o" -Wl,--wrap=sendto -Wl,--wrap=send -Wl,--wrap=azl_c_soc_send -Wl,--wrap=azl_c_soc_call -o "$OUT/soc_send_test_3ds"
# dlp_real_room_probe_3ds (1.1.5, I6 and I6t: analysis/dlp-invio-figlio-2026-12-04/PROGETTO.md, step 11): the probe of the real Download Play over the real room
# against this layer and without the sanitizers - the child our host sends to the model of Azahar's client, its datagrams counted by the layer's own soc
# counters, and the times with a send of the console faked under the layer (the link wraps sendto: Tests/dlp_real_room_probe.cpp). Its own slice of
# plugin.cpp and its own C objects (Tests/run.sh's are built with the sanitizers).
python3 Tests/plugin_dlp_extract.py Sources/ctr/plugin.cpp "$OUT/plugin_dlp_slice.inc"
gcc -O1 -g -w -c ConfigApp/dlph/dlph_wire.c -o "$OUT/dlph_wire.o"
gcc -O1 -g -w -c ConfigApp/titleshare/common/sha256.c -o "$OUT/ts_sha256.o"
g++ -std=c++17 -O1 -g -w -DAZL_E3DS=1 -IIncludes -I"$OUT" -ITests/settings_test/shim -IConfigApp/source -pthread Tests/dlp_real_room_probe.cpp ConfigApp/source/dlp_join.cpp ConfigApp/source/dlp_guest_store.cpp ConfigApp/source/dlp_guest_paths.cpp ConfigApp/source/games.cpp ConfigApp/source/settings.cpp ConfigApp/source/fileio.cpp ConfigApp/source/paths.cpp Sources/azl/dlp_hub.cpp Sources/azl/dlp_lobby_net.cpp Sources/azl/dlp_real_net.cpp Sources/azl/dlp_real_wire.cpp "$OUT/dlph_wire.o" "$OUT/ts_sha256.o" $CORE Sources/azl/log_files.cpp "$OUT"/enet_*.o -Wl,--wrap=sendto -o "$OUT/dlp_real_room_probe_3ds"
