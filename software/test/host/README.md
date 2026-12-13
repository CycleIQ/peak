# Host unit tests

Unit tests for the pure parts of the display firmware, built with the host
compiler (no ESP-IDF). C++20 with [doctest](third_party/doctest/doctest.h),
`-Wall -Wextra -Werror -pedantic`, and ASan + UBSan on by default. Why
doctest: [ADR 0001](../../docs/adr/0001-doctest-for-host-tests.md).

From the repo root:

```sh
cmake -S software/test/host -B build-host
cmake --build build-host
ctest --test-dir build-host --output-on-failure
```

- With clang: `CC=clang CXX=clang++ cmake -S software/test/host -B build-host-clang`.
  On Ubuntu, clang's sanitizers need `libclang-rt-18-dev`.
- Without sanitizers: add `-DPEAK_HOST_SANITIZERS=OFF` to the first command.
- One test case: `build-host/peak_host_tests -tc="*checksum*"`.

CI runs the same commands with gcc and clang (`Host tests` in
`.github/workflows/ci.yml`).

## Adding tests

1. Only pure code can be tested here: nothing that includes FreeRTOS, driver
   or other ESP-IDF headers. If the code you want is mixed in with those,
   move the pure part into its own `.c`/`.h` in the same component and call it
   from the original file, without changing behaviour.
2. Add that source to `CMakeLists.txt` as a library, next to
   `peak_esc_kt_frame`.
3. Write `software/test/host/<area>/test_<name>.cpp` and add it to
   `peak_host_tests`. C headers need `extern "C"` guards.
