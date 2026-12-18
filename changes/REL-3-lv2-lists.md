<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-3

## Changed

- Documentation (REL-3, LV2-16): projects from earlier versions and
  configuration lists say that LV2 now also keeps a list's entries for 9
  to 16 channels, so LV2 versions up to 1.3.32 refuse a session that holds
  them, as VST3 and the Audio Unit up to 1.3.22 do
  ([plug-ins](../docs/use/plugins.md#projects-from-earlier-versions)).
  The plug-in pages' table names VSTHost among the host notes.
