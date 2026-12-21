<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-27 decay times: research record, 20 December 2026

How the rule that decides when `convolver --inspect --response` gives an
early decay time (EDT), T20 or T30 was chosen and checked. The rule in the
product is described in the
[command-line guide](../../../use/command-line-checks.md#decay-times) and
tested by `tests/native/decay_time_tests.cpp`; this page is the evidence
behind it, for a reviewer or for anyone who wants to change a threshold.

**Result.** One policy was chosen on development data, written down, and
then run once on 644 measured responses from four published datasets that
had not been looked at.

- It gave no time that the synthetic set forbids (188 labelled cases,
  among them jrp's 66 and every counterexample from the five reviews of
  EDGE-2's earlier decay times), and missed one that the set requires.
- On the held-out responses, a time it gave for a cut-off, faded or noisy
  copy of a response was never more than 10% from the time of the response
  itself (7,223 times; 8 were between 5% and 10% off). With range gates
  alone, 280 were more than 10% off, 279 of them from faded copies.
- Within one room arrangement it gave fewer outlying times than either
  candidate of jrp's study, and fewer times: in the Arni room 2.7% of its
  T20 and T30 values were more than 10% from the arrangement's median,
  against 5.3% and 6.0%.
- It is strict about early decay time: in dEchorate and UPV it gave an
  EDT for fewer than a twentieth of the band curves, because the first
  10 dB of a response in a small room is a few strong arrivals and not a
  straight fall.

Not done: no comparison with another program's times for the same files,
no listening or expert judgement of individual curves, and subsets of each
dataset, not the whole of it.

## The policy

The frozen text is [`frozen-policy.txt`](frozen-policy.txt), written at
23:31 UTC on 20 December 2026, before any held-out response was analysed.
In short, for EDT (0 to −10 dB), T20 (−5 to −25 dB) and T30 (−5 to
−35 dB) of each band's energy decay curve:

**Measure.** Fit a least-squares line through every sample of the curve
from the first at or below the upper level to the last at or above the
lower level. The time is −60 dB over its slope. The curve itself (its
start, its noise floor and where its integration stops) is EDGE-2's and
did not change.

**Then give the time only if all three of these hold.**

| Check | What it requires | Where the number comes from |
| --- | --- | --- |
| Coverage | The curve reaches the lower level before its integration limit, and no step in level without a sample in it is larger than a tenth of the range (1, 2 and 3 dB). Steps are counted between successive samples, from the upper level to the first sample, and from the last sample to the lower level | Chosen here: the step sizes tried were 5%, 10% and 20% |
| Linearity | The line falls, and the non-linearity 1000 (1 − r²) is at most 10 per mille, r being the correlation between level and time | ISO 3382-2:2008, Annex B, which calls a decay above 10 per mille far from a straight line |
| Reliability | The decay range, where the analysis gives one, is at least 20, 35 and 45 dB. The end margin is at least 10 dB. In an octave band, bandwidth times the decay time is at least 16 | The ranges: ISO 3382-1 (noise at least 10 dB below the lower level). The end margin: chosen here, from 0 to 12 dB tried. The band limit: Jacobsen, "A note on acoustic decay measurements", 1987 |

The **end margin** is the one new measure. It is the level of the curve at
the last fitted sample, over the energy that the response's last tenth, at
its mean level, would add from that sample to the integration limit. It
asks the same question whatever the end is (a noise floor, a cut-off, a
fade-out or silence), so it does not depend on EDGE-2's classification of
the end. A noise-free decay that is cut off passes when the cut is about
16 dB below the lower level.

A time that is not given names the first check it failed, in this order:
silent band, decay range, curve ends early, coverage, end margin,
linearity, band filter. The research scripts named the band filter before
coverage and linearity, so `results/held-out.txt` shows 80 band refusals
where the product, in `results/confirm.txt`, names linearity or coverage
for the same curves. They also named the end margin before coverage,
and a curve ending early before the decay range, which moves twelve UPV
curves between those reasons. The times given are the same.

## How it was chosen

The earlier rules were each written against the counterexamples known at
the time, and each next review found another curve. This study separated
the measurement from the decision first: a research build
([`research-build.patch`](research-build.patch), applied to pull request
735's commit `9d3d309`) printed every fit with its evidence (span, largest
step, correlation, worst distance from the line, end margin) and refused
nothing. The candidate policies were then functions of that evidence in
[`scripts/harness.py`](scripts/harness.py), so any number of them could be
compared on the same fits.

Three kinds of development data, none with a hand-tuned answer:

1. **Synthetic cases with labels** ([`scripts/synth.py`](scripts/synth.py)):
   188 responses. Each time is labelled before any policy runs: required
   (with the true time and a tolerance), forbidden, or either (a refusal
   is acceptable, a time must be near the true one). They include jrp's 66
   (sparse arrivals, 19 isolated steps, echo trains, exponentials, noise
   tails, direct sound over a tail), the reviews' counterexamples, cut and
   faded tails, staircases, two-slope decays, resonances and late spikes.
2. **Measured responses** ([`scripts/prep_dev.py`](scripts/prep_dev.py)):
   472 responses. No true time is known, so the measure is agreement
   within a room: the share of given times further than 10% from the
   median of the same room, band and metric.
3. **Copies with a known answer**
   ([`scripts/variants.py`](scripts/variants.py)): 2,455 copies of 85 of
   the measured responses, cut off or faded out 15 to 60 dB down, or with
   noise added 25 to 70 dB below the loudest 10 ms. A time given for a
   copy must agree with the time of the response it was made from.

What the development data showed
([`results/reliability-rules.txt`](results/reliability-rules.txt),
[`results/policies-development.txt`](results/policies-development.txt)):

- **Range gates are not enough.** A fade-out deepens the measured range
  and bends the curve's end, so a faded copy passes the gates and gives a
  time up to a third short: 482 times more than 10% off, 449 of them from
  fades. The end margin at 10 dB with the gates left 6.
- **Correlation alone depends on the sample rate** for a jump (more
  samples either side of it raise r), and a two-sample "line" has r = −1.
  Candidate A accepted two forbidden times and candidate B one (an EDT of
  0.75 ms from two samples). The step check refuses both whatever the rate.
- **The worst distance from the line** (candidate B) refuses a direct
  sound standing above a straight tail, yet accepts broad curvature. In
  measured rooms the non-linearity separated consistent from inconsistent
  times better: at 10 per mille 2.7% of the times given in the Surrey
  rooms were more than 10% from their room's median, at 20 per mille 7.3%,
  with B at 10% 8.6%.

The labels of the synthetic set were corrected five times while it was
built, each time because the label was wrong and not to suit a policy:
the true time of a resonance (6.91 time constants), a comb filter
relabelled as the echo train it is, echo trains of four steps or fewer
labelled as plateaux, cut-off and faded tails relabelled "either" where
the end is within 16 dB of the range, and T30 of a direct sound 9 and
10 dB above its tail relabelled from required to "either", since 4 to
5 dB of the range then has no sample.

## Data

Development (in the cloud session's scratch space, not redistributed):

| Source | Responses |
| --- | --- |
| IoSR-Surrey RealRoomBRIRs, commit `b41d237` | 5 rooms × 37 directions × 2 ears, 48 kHz |
| GoogleChromeLabs web-audio-samples, commit `e549c03`, `src/sounds/impulse-responses` | 38 files, each channel on its own: measured rooms and synthetic effects |
| python-acoustics, commit `99d7920`, `tests/data` | 2 files from the OpenAIR library |

Held-out, from Zenodo, all CC BY 4.0, read with range requests so that
only the subset was downloaded ([`scripts/rangefile.py`](scripts/rangefile.py)):

| Dataset | Record and version | Subset analysed |
| --- | --- | --- |
| dEchorate | 4626590, v1.0 | 132 responses: 11 room arrangements, sources 1 and 4, microphones 1, 6, 11, 16, 21 and 26 |
| Arni variable-acoustics room (Aalto) | 6985104 | 350 responses: 36 panel combinations (6 from each archive, picked with a fixed seed), their microphones, sweeps 1 and 2 |
| UPV_RIR_DB | 19371528, v0.2 | 116 responses: 9 files (the first, middle and last of 3 rooms), sources 0 and 4, seven or eight receivers spread over each file |
| St Nicholas Chapel, Aachen | 23312556, v1.2 | 46 responses: the omnidirectional channel of each B-format file |

Each response was analysed for the whole band and for the octave bands
from 125 Hz to 8 kHz, so 644 responses are 5,152 band curves.

## Held-out results

The five measures were fixed with the policy. Everything is in
[`results/held-out.txt`](results/held-out.txt) and
[`results/variants.txt`](results/variants.txt).

**The product gives the same figures.** The research build is not the
code that ships, and EDGE-2 changed once more before it was merged (every
band is now judged up to the response's last sound). So measures 1 to 4
were run again on 21 December 2026 from the product's own JSON, with the
build of this pull request after `main` was merged in
([`scripts/confirm.py`](scripts/confirm.py),
[`results/confirm.txt`](results/confirm.txt)). Every count of times
given, every share and the copies' result are identical to the frozen
policy's rows below.

**1. Times given**, of the band curves analysed (EDT / T20 / T30):

| Policy | dEchorate (1,056) | Arni (2,800) | UPV (928) | Aachen (368) |
| --- | --- | --- | --- | --- |
| Frozen | 38 / 316 / 473 | 1,425 / 2,098 / 2,309 | 11 / 35 / 0 | 251 / 359 / 327 |
| A: span 90%, r ≤ −0.99 | 141 / 612 / 776 | 1,813 / 2,400 / 2,589 | 68 / 69 / 0 | 320 / 364 / 327 |
| B: worst error 10% | 114 / 563 / 708 | 1,313 / 2,452 / 2,610 | 63 / 72 / 0 | 258 / 361 / 327 |
| Frozen, 20 per mille | 143 / 614 / 780 | 1,820 / 2,404 / 2,590 | 69 / 69 / 0 | 320 / 364 / 327 |
| No fit checks | 1,029 / 1,055 / 1,032 | 2,753 / 2,796 / 2,780 | 764 / 99 / 0 | 368 / 364 / 327 |

A, B and "20 per mille" use the frozen reliability checks, so the rows
differ only in coverage and linearity. Most refusals are for linearity
(dEchorate: 1,002 EDT, 740 T20, 559 T30, as the product names them), then
the end margin. UPV's
responses are 0.37 s long in rooms of 0.7 to 0.8 s, so the curve is still
falling steeply at the cut: 776 of 928 T20 values and 798 T30 values fail
the end margin.

**2. Agreement within a room arrangement** (T20 and T30 together, groups
of five or more): the share further than 10% and 20% from the median.

| Policy | dEchorate | Arni | UPV | Aachen |
| --- | --- | --- | --- | --- |
| Frozen | 641 times: 15.8%, 3.3% | 4,196: 2.7%, 0.2% | 30: 6.7%, 0% | 686: 0.1%, 0% |
| A | 1,287: 21.4%, 4.9% | 4,848: 5.3%, 0.8% | 66: 16.7%, 0% | 691: 0.1%, 0% |
| B | 1,180: 21.6%, 4.4% | 4,965: 6.0%, 1.2% | 69: 14.5%, 0% | 688: 0.1%, 0% |
| Frozen, 20 per mille | 1,296: 21.6%, 5.2% | 4,853: 5.3%, 0.9% | 66: 16.7%, 0% | 691: 0.1%, 0% |
| No fit checks | 2,087: 29.5%, 8.9% | 5,576: 10.0%, 2.9% | 95: 21.1%, 6.3% | 691: 0.1%, 0% |

Agreement within a room is evidence, not proof: in a small room with
absorbers on some walls (dEchorate) the decay differs from place to
place, so some of the 15.8% is the room. The times that only the
20 per mille limit admits were outliers far more often than the rest
(about 27% in dEchorate and 22% in Arni).

**3. Repeatability** (Arni, two sweeps of the same arrangement and
microphone): 2,828 pairs of times, median difference 0.04%, 95th
percentile 0.19%, none over 5%; 10 times were given for one sweep only.
Every policy repeats this well, so the measure does not separate them.

**4. Copies with a known answer** (42 held-out responses, 1,212 copies):

| Policy | Within 5% | 5 to 10% | More than 10% off | Not given |
| --- | --- | --- | --- | --- |
| Frozen | 7,215 | 8 | 0 | 6,291 |
| Frozen, range gates without the end margin | 8,359 | 342 | 280 (279 faded) | 4,533 |
| A | 7,229 | 8 | 0 | 6,277 |
| B | 6,699 | 8 | 0 | 6,807 |

The development copies scored again with the final script: 12,375, 6 and
2 (both cut-offs) for the frozen policy.

**5. Against the datasets' own figures.** UPV's records give a "T30" of
about 0.35 s for responses 0.37 s long, from curves that reach −35 dB
at the cut; the frozen policy gives no whole-band T20 or T30 there, nor
does A or B, so there is nothing to compare. The chapel's dataset gives
multi-slope fits for each position, not T20 or T30, so the comparison is
with its description: a mid-frequency reverberation time of about 4.6 s,
against a median T30 here of 4.77 s at 500 Hz and 4.40 s at 1 kHz (T20
4.76 and 4.35 s).

## Cost

Fitting the times converts each band's curve to decibels down to −35 dB,
sample by sample. On PERF-3's workloads
([how they are made](../2026-12-20-edge-2-response-cost/README.md)),
`--inspect --response` took 5 to 30% longer than pull request 735's build
and the same memory: 0.07 s for stereo room correction at 48 kHz (0.07 s
before), 4.1 s for the 8 × 8 matrix at 96 kHz (3.9 s) and 6.8 s for a 60 s
true-stereo reverb at 96 kHz (5.7 s), in Release builds with Clang 23.1.8
on the same 4-vCPU cloud container, the two builds alternating
([`results/cost.csv`](results/cost.csv), [`scripts/cost.py`](scripts/cost.py)).

## Limits

- **The end margin sees a cut-off or a fade-out only when it is the last
  thing in the file.** Every copy in this study ends at its cut, and
  zeros after it are ignored. If quiet noise follows the cut instead
  (dither, or a recorder's floor after a gate), the last tenth is that
  noise and the check passes. The independent review of pull request 752
  measured it on 1.0 s decaying noise at 16 kHz, five seeds: with 0.25 s
  of noise 96 dB down after the cut, 8 of 122 times given were more than
  10% from the whole response's (the worst 13%), and 10 of 120 after a
  fade (15%), against none of 64 and 80 without the noise. A harder gate
  goes further: a cut 10 dB down with noise 80 dB down gave an EDT 25 to
  28% short. The checks implement the frozen policy, so this is the
  policy's limit; closing it needs a measure of the curve beyond the
  fitted range, chosen and tested as this one was.
- The held-out set tests the checks, not the fitted times' accuracy
  against another implementation. The acceptance suite checks the
  arithmetic against an independent long-double fit, and exponential
  decays against their true times.
- The thresholds of 10% for a step and 10 dB for the end margin were
  chosen on the development data. Nearby values behave similarly there
  (the tables in `results/`), but they are choices, not standards.
- A room whose decay really has two slopes fails linearity for the times
  whose range spans the bend. That is the standard's intent, and the
  curve is still printed.
- The band filters are causal. Reverse filtering would lower the
  bandwidth-time limit from 16 to 4, as Jacobsen showed; it was not tried.

## Files

- [`frozen-policy.txt`](frozen-policy.txt): the policy, the comparators
  and the five measures, as frozen.
- [`research-build.patch`](research-build.patch): the research build.
- `scripts/`: as they ran, with the session's scratch paths. `synth.py`
  and `run_synth.py` make and analyse the synthetic set, `prep_dev.py`
  and `prep_hold.py` list the measured files, `fetch_*.py` download the
  held-out subsets, `variants.py` makes the copies, and `score_synth.py`,
  `rel_score.py`, `pol_score.py`, `hold_score.py` and `var_hold_score.py`
  print the tables in `results/` (`dev_stats.py` and `var_score.py` were
  used to explore). `confirm.py` repeats the held-out measures with the
  product. The chapel's 46 files were downloaded whole.
- `results/`: the scripts' output. `synthetic-first-pass.txt` is the
  first comparison, before the end margin existed; `cost.csv` is the
  timing above.
