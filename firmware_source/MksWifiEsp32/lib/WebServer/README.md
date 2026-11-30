# WebServer (patched copy)

The `WebServer` library from the ESP32 Arduino core 3.0.4 (`libraries/WebServer`), used here in place of the core's own copy.

One change, in `src/Parsing.cpp`: for a request whose handler takes the body raw (`canRaw()`), the URL's arguments are parsed before the body is read. The core skips this, so `server.arg()` is empty for those requests and `POST /upload?X-Filename=<name>` has no file name.

License: LGPL 2.1, as in the core.
