<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-2

## Decisions: Identities and file formats

- **21 December 2026.** jrp approved the CLAP identities in
  [the registry](../plugins/identities.json), sharing VST3's parameter
  IDs. CLAP saves a little-endian 32-bit CNVS size, the CNVS state with
  settings and bypass, then the CVCS name and identity.

## Decisions: Licences and dependencies

- **21 December 2026.** jrp approved the MIT-licensed CLAP 1.2.11 headers
  for the adapter. Include the licence with distributions.

## Decisions: Plug-in behaviour

- **21 December 2026.** jrp approved deferring an active CLAP Latency
  change until reactivation. Save the chosen value in the meantime.
