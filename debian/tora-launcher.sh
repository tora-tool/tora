#!/bin/bash
# TOra with the Oracle Instant Client that comes in this package (a build
# for testers). The dynamic loader finds the client, and the libaio.so.1 it
# asks for, through LD_LIBRARY_PATH, and TOra finds the client there too.
client=/usr/lib/@MULTIARCH@/tora/instantclient
export LD_LIBRARY_PATH="$client${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec -a tora /usr/bin/tora.bin "$@"
