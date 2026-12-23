# DockPipe REST SDK v1

The Linux distribution includes the C++20 header and static archive.
For projects migrating from `Dockpipe::RestV1`, link the archive before
libcurl. With the distribution unpacked at `$PREFIX` and the chosen
libcurl development package selected by pkg-config, use

```sh
c++ -std=c++20 -I"$PREFIX/include" client.cpp "$PREFIX/lib/libdockpipe_rest_v1.a" \
  $(pkg-config --libs libcurl) -pthread -o client
```

Use libcurl 7.84 or newer with the thread-safe global initialization feature.
Construct the first client during single-threaded startup. The SDK checks
the loaded libcurl before initializing it and releases its global reference
at process shutdown. Later clients may be constructed on worker threads.

The SDK connects to the versioned DockPipe REST API on loopback using the
supplied bearer credential. DockPipe authenticates and authorizes each request.
