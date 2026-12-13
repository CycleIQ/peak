# ADR 0001: Host unit tests use doctest, vendored as one header

**Decision:** the display's host unit tests (`software/test/host/`) use
[doctest](https://github.com/doctest/doctest) 2.5.3, vendored as a single
header in `software/test/host/third_party/doctest/`, built with CMake and run
with CTest.

Status: Accepted · Issue: CycleIQ/peak#18 · Related: org
[ADR-0004](https://github.com/CycleIQ/.github/blob/main/docs/adr/0004-restricted-cpp20-for-display.md)
(restricted C++20)

Org-wide decisions are in `CycleIQ/.github` `docs/adr/`; this folder holds
decisions that only affect the display firmware.

## Context

The display rewrite (Track 4) needs host tests from day one, and the current
C firmware already has pure code worth testing (the KT frame codec). Tests are
C++20, like the rewrite, and must build with gcc and clang, with `-Werror` and
ASan/UBSan, on a laptop, in CI and in the cloud agent environment, without
network access at build time.

## Decision

- doctest, one header, checked in with its MIT `LICENSE.txt`. No
  `FetchContent`, no package manager: configure works offline and the version
  is pinned by the file itself.
- One test executable, `peak_host_tests`, registered with CTest. `main.cpp`
  holds doctest's `main()`; each area adds `test/host/<area>/test_*.cpp`.
- Firmware code under test is compiled from its real source file, never
  copied. Code that needs FreeRTOS or drivers is split so the pure part has
  its own `.c`/`.h` (for example `components/esc/kt_frame.c`).
- Test code may use the standard library and exceptions; the restricted C++20
  rules apply to firmware code, not to the tests.

## Consequences

- Upgrading doctest means replacing the header and bumping the version here.
- The vendored header is excluded from clang-format
  (`software/.clang-format-ignore`).
- Test names show up per case in doctest's output; CTest sees one test.

## Alternatives considered

- **Catch2 v3.** More features (generators, benchmarks), but v3 is a compiled
  library rather than one header, and it builds noticeably slower.
- **GoogleTest.** The usual choice for larger C++ projects, but it is a
  compiled dependency to fetch or vendor, and heavier than these tests need.
- **Unity / plain `assert` (as in `cycleiq-protocol`).** Fine for C, but the
  rewrite is C++20 and wants typed checks with useful failure messages.
