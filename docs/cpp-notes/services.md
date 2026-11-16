# Services foundation

The Qt layer between core and the UI. Core stays plain C++ and blocking; this layer supplies threads, HTTP, files and D-Bus.

## One library per area
`services/CMakeLists.txt` turns each folder under `services/src/apollo/services/` into its own static library (`apollo_services_<area>`) with `file(GLOB ... CONFIGURE_DEPENDS)`, so adding a file needs no CMake edit. Dependencies between areas are listed once there. A static library only pulls in the object files a program needs, so a test binary links just its area and what that area uses. `CMAKE_AUTOMOC` runs Qt's moc on headers with `Q_OBJECT`.

## Executor (exec/executor.hpp)
A queue of `std::function<void()>` jobs served by `std::jthread`s. `std::condition_variable_any::wait(lock, stop, pred)` sleeps until there is work or the executor stops. With one thread, jobs run in posting order. A job that throws is logged, not fatal.

## Cancellation (exec/cancel.hpp)
Core's interfaces have no stop parameter, so the stop token travels implicitly: the executor wraps each job in a `StopScope`, which sets a `thread_local std::stop_token`. `HttpClient` polls it and aborts the request; `cancellableSleep` waits on it. Each job gets a fresh `std::stop_source`, wired with `std::stop_callback` to both the executor's token and the job's own, so either can cancel it. The scope restores the previous token on destruction (RAII).

## HttpClient (net/http.hpp)
Blocking calls for worker threads. Qt's `QNetworkAccessManager` is asynchronous and tied to one thread, so each thread gets its own (`QThreadStorage`), and each call runs a local `QEventLoop` until the reply finishes, a `QTimer` deadline fires, or the stop token stops. Query strings are percent-encoded by hand because `QUrlQuery` leaves `+` alone, which servers read as a space.

## Composition root (runtime/app_services.hpp)
`AppServices` builds a `Session` of `unique_ptr`s in dependency order; C++ destroys members in reverse declaration order, so the player goes before the taste service it uses, and the `work` executor (declared last) is joined first. Config is read from worker threads (probe, Continuous Play), so it sits behind a `std::mutex` and is handed out as a copy. Results from workers come back with `QMetaObject::invokeMethod(this, lambda, Qt::QueuedConnection)`, which runs the lambda on the UI thread.

## Tests
`FakeHttpServer` (tests/support) is a `QTcpServer` on its own `QThread`, so blocking client calls on the test thread still get answers. The test `main` creates a `QCoreApplication` before Catch2 runs.
