<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# CFG-3

## For contributors

- Configurations (CFG-3): closed without reading Windows-1252. A `.cfg` or
  list stays UTF-8 text, and Convolver does not guess Windows-1252. When a
  required file name is not valid UTF-8 and no file has exactly those bytes
  (Linux can hold such a name), the error names its line and the byte that
  is wrong; an IR of a list entry that is not chosen need not resolve. See
  [configuration](../docs/use/configuration.md).

## Done

- [x] **CFG-3 — Read configurations saved in Windows-1252.** Closed 4
  December 2026: UTF-8 stays the only encoding
  ([configuration](../docs/use/configuration.md)).

## Decisions: Configuration and sound

- **4 December 2026.** Configurations and lists stay UTF-8 only (a
  byte-order mark and CRLF line endings accepted); Convolver does not guess
  Windows-1252 or another code page, because a guess could pick a different
  IR file. When a required file name is not valid UTF-8 and cannot be
  resolved by its exact bytes, the error identifies the line and the
  offending byte. A name keeps the spelling the user gave: Convolver does not
  normalise accents, so whether a composed spelling finds a decomposed name
  is up to the file system. If users turn up
  with real legacy files, an explicit conversion option is the way to
  consider, not a guess (jrp, accepting an external review of text
  encoding). See [configuration](../docs/use/configuration.md).
