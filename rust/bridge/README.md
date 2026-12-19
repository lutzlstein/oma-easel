# Qt / Rust bridge check

Run `bin/test-bridge` from the checkout with Qt 6 Core and QML, qmake6, a C++17 compiler, pkg-config, Python 3 and Cargo. The first build fetches the dependencies pinned in Cargo.lock. Build outputs go under build/rust by default.

The standalone process uses a real QQmlEngine without a window. QML stages two numeric display assignments, starts an in-memory apply, then changes one assignment before Qt handles the completion. A Rust worker queues the snapshot back to the QObject thread. QML observes the revision, reverts the edit and checks both original assignments. Exit status 0 means success. Status 1 means snapshot mismatch, 2 indicates QML creation failure and 3 indicates timeout.

This checks the integration boundary only. IDs are synthetic, one apply can run at a time, and the worker simulates completion. There is no renderer, disk write to the artwork library or provider call. The production C++ app remains independent.

## Arch checkout build

From rust/bridge/package, run `makepkg` with the declared dependencies installed. This local recipe builds and exercises a separate diagnostic executable. It needs the surrounding checkout and a populated Cargo cache or network access. It does not install anything. A clean Arch chroot build and integration into the app package are still outstanding.
