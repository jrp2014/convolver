// SPDX-License-Identifier: GPL-2.0-or-later
// Inspection reuses the loader's parser, resolver, selection and decoder, and the
// engine's own validation/accounting, so a report cannot disagree with a render.
#include "convolver/inspection.hpp"
#include "advice.hpp"
#include "config_parse.hpp"
#include "true_stereo.hpp"
#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace convolver {
namespace {
using detail::ConfigurationError;
using detail::ParsedDocument;

SourcePosition position(const detail::SourceLocation& l) {
    return {l.file, l.line, l.column};
}
std::vector<SourcePosition> chain(const detail::IncludeChain& c) {
    std::vector<SourcePosition> result;
    for (const auto& l : c)
        result.push_back(position(l));
    return result;
}
Diagnostic diagnostic(const ConfigurationError& e) {
    return {e.code(), DiagnosticSeverity::error, e.reason(), position(e.location()),
            chain(e.include_chain())};
}
std::string mismatch(int rate, std::size_t inputs, std::size_t outputs,
                     const InspectionOptions& o) {
    std::string text;
    auto add = [&](bool bad, const char* name) {
        if (bad)
            text += (text.empty() ? "" : "-and-") + std::string(name);
    };
    add(o.expected_rate && o.expected_rate != rate, "rate");
    add(o.expected_inputs && o.expected_inputs != inputs, "input");
    add(o.expected_outputs && o.expected_outputs != outputs, "output");
    return text.empty() ? text : text + "-mismatch";
}
ConfigurationSelection selection(const InspectionOptions& o) {
    return {o.expected_rate, o.expected_inputs, o.expected_outputs};
}
std::string selectors(const InspectionOptions& o) {
    std::string text;
    auto add = [&](const std::string& part) { text += (text.empty() ? "" : " and ") + part; };
    if (o.expected_rate)
        add("sample rate " + std::to_string(o.expected_rate) + " Hz");
    if (o.expected_inputs)
        add(std::to_string(o.expected_inputs) + " input channel" +
            (o.expected_inputs == 1 ? "" : "s"));
    if (o.expected_outputs)
        add(std::to_string(o.expected_outputs) + " output channel" +
            (o.expected_outputs == 1 ? "" : "s"));
    return text;
}

class Inspector {
  public:
    Inspector(const std::filesystem::path& path, const InspectionOptions& options,
              detail::InspectionLimits limits,
              std::vector<std::optional<Configuration>>* decoded = nullptr,
              detail::Chooser who = detail::Chooser::audio)
        : options_(options), limits_(limits), decoded_(decoded), who_(who) {
        report_.path = path;
        report_.options = options;
    }
    InspectionReport run() {
        if (options_.syntax_only)
            syntax_only();
        else
            resolve();
        if (dropped_)
            report_.diagnostics.push_back({"diagnostics-truncated",
                                           DiagnosticSeverity::warning,
                                           std::to_string(dropped_) +
                                               " further diagnostics were not reported (limit " +
                                               std::to_string(max_diagnostics) + ")",
                                           {},
                                           {}});
        report_.valid = !errors_ && (options_.all_configurations ? !report_.configurations.empty()
                                                                 : report_.selected.has_value());
        return std::move(report_);
    }

  private:
    // PERF-45: an error makes the report invalid, so the filters kept for
    // the caller are no longer needed; each entry keeps its place.
    void drop_decoded() noexcept {
        if (decoded_)
            for (auto& d : *decoded_)
                d.reset();
        verified_.reset();
    }
    void add(Diagnostic d) {
        if (d.severity == DiagnosticSeverity::error) {
            ++errors_;
            drop_decoded();
        }
        if (report_.diagnostics.size() < max_diagnostics)
            report_.diagnostics.push_back(std::move(d));
        else
            ++dropped_;
    }
    void fail(const ConfigurationError& e) {
        add(diagnostic(e));
        report_.traversal.push_back({e.location().file, chain(e.include_chain()), "failed",
                                     std::nullopt, std::nullopt, std::nullopt});
    }
    InspectedConfiguration leaf(const ParsedDocument& doc, const detail::IncludeChain& c) {
        const auto& p = doc.configuration;
        InspectedConfiguration result;
        result.file = doc.source;
        result.include_chain = chain(c);
        result.sample_rate = p.sample_rate;
        result.input_channels = p.input_channels;
        result.output_channels = p.output_channels;
        result.channel_mask = p.channel_mask;
        for (const auto& d : p.input_delays)
            result.input_delays.push_back({d.token, d.milliseconds, d.frames});
        for (const auto& d : p.output_delays)
            result.output_delays.push_back({d.token, d.milliseconds, d.frames});
        for (const auto& path : p.paths) {
            InspectedFilterPath f;
            f.reference = path.ir.spelling;
            f.location = position(path.ir.location);
            f.ir_channel = path.ir_channel;
            try {
                f.resolved = detail::resolve_reference(doc.source, path.ir);
            } catch (const ConfigurationError& e) {
                // Only syntax-only inspection reaches this: the resolver already
                // resolved every reference of a visited configuration.
                add(diagnostic(e));
            }
            for (const auto& r : path.inputs)
                f.inputs.push_back({r.token, r.channel, r.gain});
            for (const auto& r : path.outputs)
                f.outputs.push_back({r.token, r.channel, r.gain});
            result.paths.push_back(std::move(f));
        }
        return result;
    }
    InspectedConfiguration sound_leaf(const std::filesystem::path& path, const AudioInfo& info,
                                      const detail::IncludeChain& c) {
        InspectedConfiguration result;
        result.file = path;
        result.include_chain = chain(c);
        result.sound_file = true;
        result.sample_rate = info.sample_rate;
        result.input_channels = result.output_channels = info.channels;
        result.input_delays.resize(info.channels);
        result.output_delays.resize(info.channels);
        for (std::size_t ch = 0; ch < info.channels; ++ch) {
            InspectedFilterPath f;
            f.reference = detail::utf8_string(path);
            f.location = {path, 0, 0};
            f.resolved = path;
            f.ir_channel = ch;
            f.inputs.push_back({std::nullopt, ch, 1});
            f.outputs.push_back({std::nullopt, ch, 1});
            result.paths.push_back(std::move(f));
        }
        return result;
    }
    // Open and decode the IRs and run the engine's validation and accounting.
    void verify(InspectedConfiguration& leaf, Configuration cfg) {
        try {
            const auto analysis = analyze_configuration(cfg, options_.latency_frames);
            for (std::size_t i = 0; i < leaf.paths.size(); ++i)
                leaf.paths[i].partitions = analysis.partitions_per_path[i];
            leaf.analysis = analysis;
            leaf.coefficients_verified = true;
            if (decoded_)
                verified_ = std::move(cfg);
        } catch (const std::invalid_argument& e) {
            add({"engine", DiagnosticSeverity::error, e.what(), {leaf.file, 0, 0}, {}});
        } catch (const std::length_error& e) {
            add({"limit", DiagnosticSeverity::error, e.what(), {leaf.file, 0, 0}, {}});
        }
    }
    bool visit(const detail::Resolver::Leaf& l) {
        const auto errors = errors_;
        InspectedConfiguration result;
        int rate = 0;
        std::size_t inputs = 0, outputs = 0;
        if (l.audio) {
            const auto info = l.audio->info();
            rate = info.sample_rate;
            inputs = outputs = info.channels;
            result = sound_leaf(l.path, info, l.chain);
        } else {
            rate = l.document->configuration.sample_rate;
            inputs = l.document->configuration.input_channels;
            outputs = l.document->configuration.output_channels;
            result = leaf(*l.document, l.chain);
        }
        // EDGE-3: the second pass, as load_configuration() runs it when no
        // entry matched exactly, takes the first entry a default routing
        // fits. Its steps were recorded by the first pass, in the same order.
        auto layout = detail::FilterLayout::as_is;
        if (defaults_) {
            // A list that grew on disk between the passes has entries the
            // first pass never saw: they are not selected (jrp's review of
            // a404df0).
            if (visited_ >= leaf_steps_.size())
                return false;
            const auto index = leaf_steps_[visited_++];
            const auto fits = detail::candidate_layout(
                l.audio != nullptr, l.audio && l.audio->ambisonic(), rate, inputs, outputs,
                options_.expected_rate, options_.expected_inputs, options_.expected_outputs);
            if (!fits)
                return false;
            if (l.choose) // PERF-46: its IRs resolved, as rendering does.
                (*l.choose)();
            layout = *fits;
            report_.traversal[index].outcome = "selected";
            report_.selected = l.path;
            if (layout == detail::FilterLayout::true_stereo)
                true_stereo(result);
            result.layout =
                layout == detail::FilterLayout::true_stereo ? "true-stereo" : "each-channel";
        } else {
            SelectionStep step{l.path, chain(l.chain), "", rate, inputs, outputs};
            candidates_.push_back(
                {l.path, l.audio != nullptr, rate, inputs, outputs,
                 detail::b_format_refused(l.audio != nullptr, l.audio && l.audio->ambisonic(),
                                          inputs, outputs, options_.expected_inputs,
                                          options_.expected_outputs)});
            // PERF-46: an entry checked or chosen has its IRs resolved
            // first, as rendering does; one passed over does not.
            if (options_.all_configurations && l.choose)
                (*l.choose)();
            if (options_.all_configurations && over_limit(l, result)) {
                step.outcome = "failed";
                report_.traversal.push_back(std::move(step));
                return true; // Stops the traversal; the entries left are not checked.
            }
            if (!options_.all_configurations) {
                step.outcome = mismatch(rate, inputs, outputs, options_);
                // PERF-44: a file that is not a list is the only entry either
                // pass visits, so it is taken now as the second pass would
                // take it, and the file is read once.
                const auto fits = step.outcome.empty() || !l.chain.empty() || !second_pass_allowed()
                                      ? std::nullopt
                                      : detail::candidate_layout(
                                            l.audio != nullptr, l.audio && l.audio->ambisonic(),
                                            rate, inputs, outputs, options_.expected_rate,
                                            options_.expected_inputs, options_.expected_outputs);
                if (!step.outcome.empty() && !fits) {
                    // As in rendering, an unselected entry's IRs are not opened.
                    leaf_steps_.push_back(report_.traversal.size());
                    report_.traversal.push_back(std::move(step));
                    return false;
                }
                if (fits) {
                    defaults_ = true;
                    layout = *fits;
                    if (layout == detail::FilterLayout::true_stereo)
                        true_stereo(result);
                    result.layout = layout == detail::FilterLayout::true_stereo ? "true-stereo"
                                                                                : "each-channel";
                }
                if (l.choose)
                    (*l.choose)();
                report_.selected = l.path;
            }
            step.outcome = options_.all_configurations ? "validated" : "selected";
            report_.traversal.push_back(std::move(step));
        }
        if (l.document)
            portability(*l.document, l.chain);
        // Rendering decodes one leaf, so each validated entry gets the full budget.
        if (options_.all_configurations)
            budget_ = 0;
        try {
            if (l.audio) {
                auto cfg = detail::decode_audio_filter(*l.audio, budget_, {l.path, 0, 0});
                for (auto& f : result.paths) {
                    f.ir_sample_rate = rate;
                    f.ir_file_channels = inputs;
                    f.ir_frames = cfg.paths[f.ir_channel].impulse.size();
                }
                // Verified as it renders, laid out on the requested channels
                // (Codex review of c246693: the engine's limits apply to the
                // paths repeated for each channel); the paths reported stay
                // the file's own.
                if (layout != detail::FilterLayout::as_is)
                    cfg = detail::laid_out(std::move(cfg), layout, options_.expected_inputs);
                verify(result, std::move(cfg));
            } else {
                auto cfg = detail::configuration_graph(l.document->configuration);
                const auto decoded =
                    detail::decode_impulses(*l.document, cfg, budget_, detail::libsndfile_files(),
                                            options_.raw_filter_encoding, who_);
                for (std::size_t i = 0; i < decoded.size(); ++i) {
                    auto& f = result.paths[i];
                    f.resolved = decoded[i].resolved;
                    f.ir_sample_rate = decoded[i].info.sample_rate;
                    f.ir_file_channels = decoded[i].info.channels;
                    f.ir_frames = decoded[i].frames;
                    f.raw_encoding = decoded[i].raw;
                }
                if (layout == detail::FilterLayout::each_channel)
                    cfg = detail::laid_out(std::move(cfg), layout, options_.expected_inputs);
                verify(result, std::move(cfg));
            }
        } catch (ConfigurationError& e) {
            // The resolver adds list context to exceptions it sees; this one is
            // handled here, so attach this leaf's chain directly.
            for (auto it = l.chain.rbegin(); it != l.chain.rend(); ++it)
                e.included_from(*it);
            add(diagnostic(e));
        }
        samples_ += budget_;
        result.valid = errors_ == errors;
        report_.configurations.push_back(std::move(result));
        if (decoded_) {
            // Kept only while the report can still be valid: a list that will
            // be refused holds no filters (found by the independent review).
            if (errors_)
                decoded_->emplace_back();
            else
                decoded_->push_back(std::move(verified_));
            verified_.reset();
        }
        // Selected rendering stops at the first match; all-entry mode continues.
        return !options_.all_configurations;
    }
    // ROBUST-2: --all-configurations verifies each entry with a render's whole
    // decoding budget, so without a limit a long list of long filters could
    // keep it decoding and preparing for many minutes, and a list of wide
    // configurations build a report of millions of paths. It stops, with one
    // error, before the next entry once the entries checked have decoded the
    // sample limit (the entry that crosses it is checked in full), or before
    // an entry that would take the paths or routes reported past their limit,
    // so the report never holds them.
    bool over_limit(const detail::Resolver::Leaf& l, const InspectedConfiguration& entry) {
        const auto paths = entry.paths.size();
        std::size_t routes = 0;
        for (const auto& p : entry.paths)
            routes += p.inputs.size() + p.outputs.size();
        std::string problem, cause;
        if (samples_ >= limits_.samples) {
            problem = "the entries checked so far decoded " + std::to_string(samples_) +
                      " IR samples, and one --all-configurations check stops after " +
                      std::to_string(limits_.samples);
            cause = "Each entry's filters are decoded and prepared as a render would, so a long "
                    "list of long filters would take a long time.";
        } else if (paths > limits_.paths - paths_) {
            problem = "this entry would take the filter paths reported past " +
                      std::to_string(limits_.paths) +
                      ", the most one --all-configurations check reports";
            cause = "Every path of every entry is reported, so a long list of configurations "
                    "with many paths would make a very large report.";
        } else if (routes > limits_.routes - routes_) {
            problem = "this entry would take the routes reported past " +
                      std::to_string(limits_.routes) +
                      ", the most one --all-configurations check reports";
            cause = "Every route of every path is reported, so a long list of configurations "
                    "with many routes would make a very large report.";
        } else {
            paths_ += paths;
            routes_ += routes;
            return false;
        }
        limited_ = true;
        // Kept even past max_diagnostics: it is the one error that says why
        // the check stopped.
        ++errors_;
        drop_decoded();
        report_.diagnostics.push_back(
            {"limit",
             DiagnosticSeverity::error,
             detail::advice_text({"stopped before this entry: " + problem, cause,
                                  "Check the rest of the list in smaller lists, or inspect the "
                                  "entry a render would use with --sample-rate and the channel "
                                  "counts instead of --all-configurations.",
                                  "The check is incomplete: this entry and every entry after "
                                  "it were not checked."}),
             {l.path, 0, 0},
             chain(l.chain)});
        return true;
    }
    void resolve() {
        detail::Resolver::ErrorHandler on_error;
        if (options_.all_configurations)
            on_error = [this](const ConfigurationError& e) {
                fail(e);
                return true;
            };
        detail::Resolver resolver(
            [this](const detail::Resolver::Leaf& l) { return visit(l); }, on_error,
            [this](const ParsedDocument& doc, const detail::IncludeChain& c) {
                report_.traversal.push_back(
                    {doc.source, chain(c), "list", std::nullopt, std::nullopt, std::nullopt});
                portability(doc, c);
            },
            detail::Resolver::from(detail::libsndfile_files()));
        bool stopped = false;
        try {
            stopped = resolver.run(report_.path);
            // EDGE-3: as load_configuration() does, when no entry matched
            // exactly, the first entry a default routing fits.
            // PERF-44: and only when an entry the first pass saw could be
            // laid out on the channels asked for.
            if (!stopped && second_pass_allowed() &&
                std::any_of(candidates_.begin(), candidates_.end(), [this](const auto& c) {
                    return detail::candidate_layout(
                               c.sound_file, c.ambisonic, c.sample_rate, c.input_channels,
                               c.output_channels, options_.expected_rate, options_.expected_inputs,
                               options_.expected_outputs)
                        .has_value();
                })) {
                defaults_ = true;
                detail::Resolver again([this](const detail::Resolver::Leaf& l) { return visit(l); },
                                       {}, {}, detail::Resolver::from(detail::libsndfile_files()));
                stopped = again.run(report_.path);
            }
        } catch (const ConfigurationError& e) {
            fail(e);
            return;
        }
        if (options_.all_configurations) {
            report_.selection_reason = limited_ ? "incomplete: entries validated until a limit "
                                                  "stopped the check (--all-configurations)"
                                                : "every entry validated (--all-configurations)";
            return;
        }
        const auto wanted = selectors(options_);
        if (!stopped) {
            const bool list =
                !report_.traversal.empty() && report_.traversal.front().outcome == "list";
            add({"no-match",
                 DiagnosticSeverity::error,
                 detail::advice_text(detail::explain_no_match(report_.path, list, candidates_,
                                                              selection(options_),
                                                              "the requested selection")),
                 {report_.path, 0, 0},
                 {}});
            report_.selection_reason = "no entry matches " + wanted;
            return;
        }
        const bool list = !report_.traversal.empty() && report_.traversal.front().outcome == "list";
        if (!list)
            report_.selection_reason =
                wanted.empty() ? "single configuration" : "single configuration matching " + wanted;
        else
            report_.selection_reason = wanted.empty() ? "first entry (no selectors given)"
                                                      : "first entry matching " + wanted;
        if (defaults_)
            report_.selection_reason = std::string(list ? "first entry" : "single configuration") +
                                       (report_.configurations.back().layout == "true-stereo"
                                            ? " playing as true stereo on "
                                            : " playing on each of ") +
                                       std::to_string(options_.expected_inputs) +
                                       " input channels (none matches " + wanted + " exactly)";
    }
    // EDGE-3: whether a selection with no exact match may take the first
    // entry a default routing fits.
    bool second_pass_allowed() const noexcept {
        return !options_.all_configurations && options_.expected_inputs >= 2 && !errors_;
    }
    // EDGE-3: a four-channel IR file's paths as true stereo plays them.
    static void true_stereo(InspectedConfiguration& c) {
        for (std::size_t i = 0; i < c.paths.size() && i < 4; ++i) {
            c.paths[i].inputs = {{std::nullopt, detail::true_stereo_routes[i].input, 1}};
            c.paths[i].outputs = {{std::nullopt, detail::true_stereo_routes[i].output, 1}};
        }
        c.input_channels = c.output_channels = 2;
        c.input_delays.resize(2);
        c.output_delays.resize(2);
    }
    void syntax_only() {
        const auto& path = report_.path;
        report_.selection_reason = "syntax-only check of one configuration file";
        std::unique_ptr<AudioReader> audio;
        std::optional<Advice> refused; // DIAG-6, as Resolver::visit() reports it.
        try {
            audio = std::make_unique<AudioReader>(path);
        } catch (const std::runtime_error& e) { // Not a sound file: parse as text.
            if (detail::header_marker(path) == detail::HeaderMarker::container)
                refused = detail::advice_of(e);
        }
        auto scope = [&](const char* what) {
            add({"syntax-only-scope",
                 DiagnosticSeverity::error,
                 std::string(what) +
                     "; --syntax-only checks one configuration text file. Inspect without "
                     "--syntax-only to verify IR files and lists",
                 {path, 0, 0},
                 {}});
        };
        if (audio) {
            scope("this is an IR file");
            return;
        }
        ParsedDocument doc;
        try {
            const auto text = detail::read_configuration_text(path);
            if (refused && detail::not_configuration_text(text))
                throw detail::refused_sound_file(path, std::move(*refused));
            doc = detail::parse_configuration_text(text, path);
        } catch (const ConfigurationError& e) {
            fail(e);
            return;
        }
        const auto& p = doc.configuration;
        if (doc.kind == ParsedDocument::Kind::list) {
            report_.traversal.push_back(
                {path, {}, "list", std::nullopt, std::nullopt, std::nullopt});
            scope("this is a configuration list");
            return;
        }
        auto outcome = mismatch(p.sample_rate, p.input_channels, p.output_channels, options_);
        // EDGE-3: a configuration with one input and one output plays on each
        // channel; a four-channel one is not an IR file, so plays as written.
        const bool each = !outcome.empty() &&
                          detail::candidate_layout(
                              false, false, p.sample_rate, p.input_channels, p.output_channels,
                              options_.expected_rate, options_.expected_inputs,
                              options_.expected_outputs) == detail::FilterLayout::each_channel;
        if (each)
            outcome.clear();
        report_.traversal.push_back({path,
                                     {},
                                     outcome.empty() ? "selected" : outcome,
                                     p.sample_rate,
                                     p.input_channels,
                                     p.output_channels});
        if (!outcome.empty())
            add({"no-match",
                 DiagnosticSeverity::error,
                 detail::advice_text(detail::explain_no_match(
                     path, false,
                     {{path, false, p.sample_rate, p.input_channels, p.output_channels}},
                     selection(options_), "the requested selection")),
                 {path, p.header_line, 0},
                 {}});
        else
            report_.selected = path;
        auto result = leaf(doc, {});
        if (each) {
            result.layout = "each-channel";
            report_.selection_reason = "single configuration playing on each of " +
                                       std::to_string(options_.expected_inputs) +
                                       " input channels (syntax only)";
        }
        portability(doc, {});
        result.valid = !errors_;
        report_.configurations.push_back(std::move(result));
        if (decoded_)
            decoded_->emplace_back();
    }

    // InspectionProfile::portable_paths: warn about references that work here but
    // will not travel. Nothing is rewritten and selection is unaffected.
    void portability(const ParsedDocument& doc, const detail::IncludeChain& c) {
        if (options_.profile != InspectionProfile::portable_paths)
            return;
        const auto& refs = doc.kind == ParsedDocument::Kind::list ? doc.entries : [&] {
            std::vector<detail::ParsedReference> irs;
            for (const auto& p : doc.configuration.paths)
                irs.push_back(p.ir);
            return irs;
        }();
        for (const auto& ref : refs)
            for (auto& [code, message] : portability_problems(doc.source, ref.spelling))
                add({code, DiagnosticSeverity::warning, message, position(ref.location), chain(c)});
        if (doc.kind != ParsedDocument::Kind::configuration)
            return;
        const auto encoding = raw_encoding_name(options_.raw_filter_encoding);
        const std::string others =
            "other programs that read .cfg files expect sound files such as WAV";
        for (const auto& p : doc.configuration.paths) {
            std::string message;
            // Syntax-only inspection opens no filter, so the name is all it has.
            if (options_.syntax_only) {
                if (detail::raw_filter_name(lexical_reference(p.ir.spelling)))
                    message = "'" + p.ir.spelling +
                              "' is named like a raw filter (.pcm or .raw); if it has no "
                              "sound-file header, Convolver reads it as mono " +
                              encoding + ", but " + others +
                              " (--syntax-only did not open it to check)";
            } else if (raw_filter_reference(doc.source, p.ir, raw_files_))
                message = "'" + p.ir.spelling + "' is a raw filter; Convolver reads it as mono " +
                          encoding + ", but " + others;
            if (!message.empty())
                add({"raw-filter", DiagnosticSeverity::warning, message, position(p.ir.location),
                     chain(c)});
        }
    }
    static std::filesystem::path lexical_reference(std::string spelling) {
        std::replace(spelling.begin(), spelling.end(), '\\', '/');
        return std::filesystem::path(std::u8string(spelling.begin(), spelling.end()));
    }
    // Opens the file to look for a sound-file header: not for syntax-only use.
    // PERF-45: once for each file, however many paths name it.
    static bool raw_filter_reference(const std::filesystem::path& owner,
                                     const detail::ParsedReference& ref,
                                     std::map<std::filesystem::path, bool>& known) {
        try {
            const auto resolved = detail::resolve_reference(owner, ref);
            if (const auto found = known.find(resolved); found != known.end())
                return found->second;
            const auto raw = detail::raw_filter(resolved, detail::libsndfile_files());
            known.emplace(resolved, raw);
            return raw;
        } catch (const ConfigurationError&) {
            return false; // A nonportable path is reported on its own.
        }
    }
    // PERF-45: a folder's names, read once (at most 99,999, as each search
    // stopped), in the order the system lists them.
    const std::vector<std::u8string>& listing(const std::filesystem::path& dir) {
        if (const auto found = listings_.find(dir); found != listings_.end())
            return found->second;
        std::vector<std::u8string> names;
        std::error_code ec;
        std::size_t seen = 0;
        for (auto it = std::filesystem::directory_iterator(dir.empty() ? "." : dir, ec);
             !ec && it != std::filesystem::directory_iterator() && ++seen < 100000;
             it.increment(ec))
            names.push_back(it->path().filename().u8string());
        return listings_.emplace(dir, std::move(names)).first->second;
    }
    std::vector<std::pair<std::string, std::string>>
    portability_problems(const std::filesystem::path& owner, const std::string& spelling) {
        std::vector<std::pair<std::string, std::string>> found;
        const auto quoted = "'" + spelling + "'";
        for (const char bad : std::string_view("<>\"|?*"))
            if (spelling.find(bad) != std::string::npos) {
                found.emplace_back("windows-invalid-name",
                                   quoted + " contains a character Windows filenames cannot use");
                break;
            }
        const auto lexical = lexical_reference(spelling);
        if (lexical.has_root_name() || lexical.has_root_directory()) {
            found.emplace_back("absolute-reference",
                               quoted + " is an absolute path, which only resolves on this "
                                        "machine; give the path relative to the configuration");
            return found;
        }
        std::error_code ec;
        const auto root =
            std::filesystem::absolute(report_.path, ec).parent_path().lexically_normal();
        const auto target =
            std::filesystem::absolute(owner.parent_path() / lexical, ec).lexically_normal();
        const auto inside = target.lexically_relative(root);
        if (!ec && (inside.empty() || *inside.begin() == ".."))
            found.emplace_back("outside-tree",
                               quoted + " points outside the folder of " +
                                   detail::utf8_string(report_.path.filename()) +
                                   "; a copy of that folder alone will not include it");
        // Compare each component with the stored directory entry, so case differences
        // are found even where this filesystem ignores case.
        auto dir = owner.parent_path();
        for (const auto& part : lexical) {
            const auto name = part.u8string();
            if (name.empty() || name == u8".")
                continue;
            if (name == u8"..") {
                dir /= part;
                continue;
            }
            std::optional<std::u8string> folded;
            bool exact = false;
            for (const auto& entry : listing(dir)) {
                if (entry == name) {
                    exact = true;
                    break;
                }
                if (!folded && entry.size() == name.size() &&
                    std::equal(entry.begin(), entry.end(), name.begin(), [](char8_t a, char8_t b) {
                        auto lower = [](char8_t x) {
                            return x >= u8'A' && x <= u8'Z' ? static_cast<char8_t>(x + 32) : x;
                        };
                        return lower(a) == lower(b);
                    }))
                    folded = entry;
            }
            if (exact) {
                dir /= part;
                continue;
            }
            if (folded)
                found.emplace_back("case-mismatch",
                                   quoted + " differs in letter case from the disk: '" +
                                       std::string(name.begin(), name.end()) + "' is '" +
                                       std::string(folded->begin(), folded->end()) +
                                       "'; case-sensitive filesystems will not find it");
            break;
        }
        return found;
    }
    static constexpr std::size_t max_diagnostics = 256;
    InspectionOptions options_;
    InspectionReport report_;
    std::size_t errors_ = 0, dropped_ = 0;
    detail::InspectionLimits limits_;
    std::size_t budget_ = 0;
    std::size_t samples_ = 0, paths_ = 0, routes_ = 0; // --all-configurations totals (ROBUST-2).
    bool limited_ = false;
    std::vector<detail::SelectionCandidate> candidates_; // Leaves visited, for no-match help.
    // PERF-45: --profile portable-paths' folder listings and raw-filter checks.
    std::map<std::filesystem::path, std::vector<std::u8string>> listings_;
    std::map<std::filesystem::path, bool> raw_files_;
    // PERF-45: each entry's filter as verified, beside report_.configurations.
    std::vector<std::optional<Configuration>>* decoded_ = nullptr;
    detail::Chooser who_ = detail::Chooser::audio; // Whose words raw-filter advice uses.
    std::optional<Configuration> verified_;
    // EDGE-3: the second selection pass, the first pass's leaf steps it may
    // select (traversal indices, in visiting order) and how many it visited.
    bool defaults_ = false;
    std::vector<std::size_t> leaf_steps_;
    std::size_t visited_ = 0;
};
} // namespace

InspectionReport inspect_configuration(const std::filesystem::path& path,
                                       const InspectionOptions& options) {
    return detail::inspect_configuration(path, options, {});
}
InspectionReport detail::inspect_configuration(const std::filesystem::path& path,
                                               const InspectionOptions& options,
                                               InspectionLimits limits,
                                               std::vector<std::optional<Configuration>>* decoded,
                                               Chooser who) {
    if (options.expected_rate < 0 || options.expected_rate > max_sample_rate ||
        options.expected_inputs > max_channel_count || options.expected_outputs > max_channel_count)
        throw std::invalid_argument("expected audio properties out of range");
    if (options.raw_filter_encoding.sample == SampleType::pcm8)
        throw std::invalid_argument("raw filters have no 8-bit sample type");
    if (options.latency_frames > max_block_frames)
        throw std::invalid_argument("latency_frames must be between 0 and " +
                                    std::to_string(max_block_frames));
    if (options.all_configurations &&
        (options.expected_rate || options.expected_inputs || options.expected_outputs))
        throw std::invalid_argument(
            "all-configuration validation cannot be combined with rate or channel selectors");
    if (options.all_configurations && options.syntax_only)
        throw std::invalid_argument("syntax-only and all-configuration modes are exclusive");
    if (path.empty() || path == "-")
        throw std::invalid_argument("configuration must be a file");
    if (decoded)
        decoded->clear();
    return Inspector(path, options, limits, decoded, who).run();
}
} // namespace convolver
