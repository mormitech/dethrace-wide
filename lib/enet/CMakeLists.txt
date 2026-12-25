add_library(enet STATIC
    callbacks.c
    compress.c
    host.c
    list.c
    packet.c
    peer.c
    protocol.c
    unix.c
    win32.c
)

target_include_directories(enet SYSTEM PUBLIC include)

# Every packet passes through src/harness/net/udp.c (artificial delay and loss)
set_source_files_properties(protocol.c PROPERTIES COMPILE_DEFINITIONS "enet_socket_send=Udp_SocketSend;enet_socket_receive=Udp_SocketReceive")

if(WIN32)
    target_link_libraries(enet PUBLIC ws2_32 winmm)
    target_compile_definitions(enet PRIVATE _WINSOCK_DEPRECATED_NO_WARNINGS _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_definitions(enet PRIVATE HAS_FCNTL=1 HAS_POLL=1 HAS_GETADDRINFO=1 HAS_GETNAMEINFO=1 HAS_INET_PTON=1 HAS_INET_NTOP=1
        HAS_MSGHDR_FLAGS=1 HAS_SOCKLEN_T=1)
endif()
