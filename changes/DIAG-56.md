<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-56

## Changed

- `convolver --inspect`, `--validate`, `--pipewire-config` and `--compare`
  report a mistake on the command line as rendering does (DIAG-56): the
  problem, its cause where that helps and a fix, with exit status 2 as
  before. They printed one line and then the whole list of options, and
  `--compare` said only that it takes two files, whatever was wrong. Now a
  value an option does not take is quoted with the range it must be in, two
  options that cannot be used together are both named, an option one of
  these modes does not have is named, `--compare` says how many files it was
  given or which option it does not take, and `--compare` after another
  option says that it must come first. `--help` after the mode still
  prints its options. An option given twice still keeps its last value, and
  a second `--inspect`, `--validate` or `--pipewire-config` is still
  refused. See
  [exit status](../docs/use/command-line.md#exit-status).

## For contributors

- `detail::bad_option()` in `portable/advice.hpp` throws a `UsageError`
  with its cause and fix for every mode of `convolver` (DIAG-56); rendering
  had its own copy, and inspection its own exception type.

## Done

- [x] **DIAG-56 — Report a command-line mistake the same way in every mode
  of `convolver`.** 27 December 2026, from the audit of v1.4.116
  ([exit status](../docs/use/command-line.md#exit-status)).
