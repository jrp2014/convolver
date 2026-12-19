<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Outside engineering review of 1.4.10, 19 December 2026

An outside refactoring and hardening review of the 1.4.10 sources was checked,
finding by finding, against `main` at `ffd40f2` (1.4.23) on 19 December 2026,
by reading the code (and, for the dead include, compiling without it). No race
was reproduced and nothing was benchmarked. jrp checked the substantive claims
too, against the SDKs and the open pull requests, and set the order the
[TODO items](../../../TODO.md#outside-engineering-review-of-19-december-2026)
follow. The review's identifiers (H1a, O1, S4 and so on) are its own.

| Finding | Verdict | Evidence | Item |
| --- | --- | --- | --- |
| H1a LV2 fault report race | Partly | run() can store its total after work() stored a newer one; no interleaving that loses or repeats a report is shown yet | DIAG-46 |
| H1b VST3 shared text converter | Partly | The converter is shared, but Steinberg makes getParamStringByValue a UI-thread call; the code says so too | VST3-39 |
| H1c VST3 setParamNormalized off the UI thread | Partly | The unlocked writes are real, but the SDK's own parameter objects are not thread-safe either, so a fix is a design; no host shown to do it | VST3-40 |
| H1d VST3 Bridges table | Partly | Not Immortal: holds. random_device in remove(): does not | VST3-41 |
| H1e AU notify_status and stream formats | Holds | notify_status can block right after a lock it only tried (narrow window). The stream-format read is plausible, Mac-only | AU-23 |
| H1f FileWatch sampler | Partly | Idle workers end at once; the unload join is deliberate | PLUG-106 (reuse only) |
| H2 refusal details | Partly | VST3 can log an older refusal's figures when HostProcessor counts an invalid call itself; torn reads only mix figures | DIAG-47 |
| H3 CMake JSON | Holds | Latent: no quote or backslash in release flags today | REL-52 |
| H3 candidate isolation | Holds | prepare() reads identities.json and prune-old-examples.sh from the checkout, not the archive | REL-51 |
| H3 UTF-8 encoding | Holds | 329 calls named no encoding: 40 under scripts/ (21 in scripts/release/) and 289 under tests/; jrp counted 37 in scripts. Ruff's PLW1514 is a preview rule and flags only calls on objects it knows are a Path, so it misses (ROOT / 'x').read_text() | REL-53 |
| H3 main() wrappers | Holds | collect_candidate.py and fetch_nsis.py run at import | CI-114 |
| O1 re-validation in estimate_attenuation | Holds | Every caller has validated already | PERF-84 |
| O1 five checks on a list restore | Holds | decode, check_host_list, storable_host_list, tail frames, estimate | PERF-84 |
| O1 plays_silence after filter_key | Partly | Returns at the first sound tap, so rarely a full scan | PERF-84, if measured |
| O1 shared FFT scratch, pre-indexed pairs | Holds | #721 moves this code | After EDGE-4 (#721) |
| O2 steady-state fills | Holds | old_share is filled and never read; no gain measured yet | PERF-85 |
| O2 seq_cst atomics in VST3 | Partly | ARM64 uses ldar/stlr, no full barrier; small cost per block | Not taken |
| O3a HostReport on headless VST3 changes | Partly | PERF-64 already builds it only when its count changes | PERF-86 |
| O3b has_examples file checks | Holds | Nine local file checks per report change | PLUG-102 (#675) |
| O4a filter_file opens | Holds | Only for an unsuited file | PERF-84, if measured |
| O4b AU Latency queue run | Does not hold | The run finds nothing to do | Not taken |
| O4c LV2 cleanup wait | Does not hold | Waits for a host call that may never come | Not taken |
| S1 dead include in inspection_cli.cpp | Holds | Checked: it compiles without it | API-5 |
| S1 host.hpp, host.cpp, host_report.cpp splits | Holds | Facts hold; split only around a real dependency boundary; report codec separation in step 5 | PLUG-104 |
| S2 WindowPresenter, editor_win split | Holds | Facts hold | PLUG-102, then PLUG-105 |
| S3 LV2 onto HostInstance | Holds | Facts hold; the design is documented | LV2-17 |
| S4 load_configuration flags | Holds | 10 parameters, two pairs of adjacent flags, 122 calls | API-4 |
| S4 duplicate render-option list | Holds | Drift risk; the lists match today | API-5 |
| S5 speaker tables | Partly | host.cpp has a static_assert; the PipeWire table has none | API-5 |
| S5 CONVOLVER_LOG check twice | Holds | Three lines | API-5 |
| S5 unused interleave kernels | Holds | Only tests call them | API-5 |
| S5 hand-rolled Immortal | Holds | fft_fftw.cpp and host_processor.cpp | API-5 |
| T1 CMake | Partly | COMPILE_FLAGS holds; the rest is size | Not taken |
| T2 parser and single-source bugs | Holds | Image regex, macOS 15.0 in four files, two check_repository regexes, nightly comment stripping | CI-114 |
| T2 script splits, API helpers | Holds | Facts hold | CI-114 (API and policy only) |
| T3, T4 tests and workflows | Partly | Two shared allocator headers exist already | TEST-4 (named cases only) |
