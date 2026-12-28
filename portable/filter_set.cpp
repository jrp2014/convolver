// SPDX-License-Identifier: GPL-2.0-or-later
#include "filter_set.hpp"
#include "config_parse.hpp"
#include "file_pair.hpp"
#include "host_common.hpp"
#include "host_report.hpp"
#include "list_selection.hpp"
#include "presets.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>

namespace convolver {
namespace {
using detail::AdvisedError;
using detail::FilePair;
using detail::Side;
using detail::utf8_path;
using detail::utf8_string;
namespace fs = std::filesystem;

[[noreturn]] void refuse(Advice advice) {
    throw AdvisedError<std::runtime_error>(std::move(advice));
}
bool there(const fs::path& path) {
    std::error_code ec;
    return fs::exists(path, ec);
}
bool folder(const fs::path& path) {
    std::error_code ec;
    return fs::is_directory(path, ec);
}
std::string name_of(const std::string& path) {
    return utf8_string(utf8_path(path).filename());
}
// "A, B and C", at most `most` of them.
std::string named(const std::vector<std::string>& names, std::size_t most = 6) {
    std::string text;
    const auto shown = std::min(names.size(), most);
    for (std::size_t i = 0; i < shown; ++i)
        text += (i == 0 ? "" : i + 1 == shown && shown == names.size() ? " and " : ", ") + names[i];
    if (shown < names.size())
        text += " and " + std::to_string(names.size() - shown) + " more";
    return text;
}
// ASCII alone, whatever the locale.
std::string lowered(std::string text) {
    std::ranges::transform(text, text.begin(), [](char c) {
        return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c;
    });
    return text;
}
std::string channels(std::size_t count) {
    return std::to_string(count) + (count == 1 ? " channel" : " channels");
}

// The two files of a pair as one: the left file's channels, then the right
// file's, and silence after the end of the shorter one.
class JoinedFile final : public detail::SoundFile {
  public:
    JoinedFile(std::unique_ptr<SoundFile> left, std::unique_ptr<SoundFile> right, FilePair pair)
        : left_(std::move(left)), right_(std::move(right)),
          each_(static_cast<std::size_t>(left_->info().channels)), pair_(std::move(pair)) {}
    AudioInfo info() const noexcept override {
        auto both = left_->info();
        both.channels *= 2;
        return both;
    }
    std::optional<std::size_t> declared_frames() const noexcept override {
        const auto left = left_->declared_frames(), right = right_->declared_frames();
        return left && right ? std::optional(std::max(*left, *right)) : std::nullopt;
    }
    bool ambisonic() const noexcept override {
        return left_->ambisonic() || right_->ambisonic();
    }
    std::size_t read(std::span<float> interleaved) override {
        const auto frames = interleaved.size() / (each_ * 2);
        part_.resize(frames * each_);
        std::ranges::fill(interleaved, 0.0f);
        std::size_t longest = 0;
        for (std::size_t side = 0; side < 2; ++side) {
            auto& file = side ? *right_ : *left_;
            // A reader may give fewer frames than asked for before its end.
            std::size_t got = 0;
            while (got < frames) {
                const auto more = file.read(std::span(part_).subspan(got * each_));
                if (!more)
                    break;
                got += more;
            }
            // A lone empty file is refused; as a side it must not play as silence.
            if (!started_ && frames && !got)
                refuse({.problem = name_of(side ? pair_.right : pair_.left) + " holds no samples",
                        .cause = "One side of the pair would play as silence.",
                        .fix = "Export that file again from the program that made it."});
            for (std::size_t f = 0; f < got; ++f)
                for (std::size_t c = 0; c < each_; ++c)
                    interleaved[(f * 2 + side) * each_ + c] = part_[f * each_ + c];
            longest = std::max(longest, got);
        }
        started_ = started_ || frames;
        return longest;
    }
    void close() override {
        left_->close();
        right_->close();
    }

  private:
    std::unique_ptr<SoundFile> left_, right_;
    std::size_t each_;
    FilePair pair_;
    bool started_ = false;
    std::vector<float> part_;
};

std::unique_ptr<detail::SoundFile> open_pair(const FilePair& pair,
                                             const detail::SoundFiles& reader) {
    auto left = reader.open(utf8_path(pair.left));
    auto right = reader.open(utf8_path(pair.right));
    const auto l = left->info(), r = right->info();
    const auto left_name = name_of(pair.left), right_name = name_of(pair.right);
    const std::string together = "A left and a right file play as one filter only when both have ";
    if (l.sample_rate != r.sample_rate)
        refuse({.problem = "the two files have different sample rates",
                .cause = together + "the same sample rate. " + left_name + " is at " +
                         std::to_string(l.sample_rate) + " Hz and " + right_name + " at " +
                         std::to_string(r.sample_rate) + " Hz.",
                .fix = "Choose a left and a right file made at the same rate."});
    if (l.channels != r.channels)
        refuse({.problem = "the two files have different channel counts",
                .cause = together + "one channel, or both have two. " + left_name + " has " +
                         channels(l.channels) + " and " + right_name + " " + channels(r.channels) +
                         ".",
                .fix = "Choose a left and a right file with the same channel count."});
    if (l.channels > 2)
        refuse({.problem = "the two files have " + channels(l.channels) + " each",
                .cause = together + "one channel, or both have two.",
                .fix = "Load one of them on its own, or name their channels in a .cfg."});
    return std::make_unique<JoinedFile>(std::move(left), std::move(right), pair);
}

enum class Kind { list, configuration, sound, preset };
// A list or a .cfg by its text; none for any other text, or for a list in
// which no name leads to a file.
std::optional<Kind> kind_by_text(const fs::path& path) {
    detail::ParsedDocument document;
    try {
        const auto text = detail::read_configuration_text(path, true);
        if (detail::not_configuration_text(text))
            return std::nullopt;
        document = detail::parse_configuration_text(text, path);
    } catch (const std::exception&) {
        return std::nullopt;
    }
    if (document.kind == detail::ParsedDocument::Kind::configuration)
        return Kind::configuration;
    const auto owner = detail::real_owner(path);
    for (const auto& entry : document.entries)
        try {
            std::error_code ec;
            if (fs::is_regular_file(detail::resolve_from(owner, entry), ec))
                return Kind::list;
        } catch (const std::exception&) {
            // Such as another system's path: the load refuses it by its line.
            continue;
        }
    return std::nullopt;
}
// Whether a file in a folder is a filter, and of which kind: a sound file or a
// preset by its name, and a .cfg or .txt file by its text, as the loader tells
// a list from a .cfg. A list has a name in it that leads to a file, so that a
// note beside the filters is not taken for one; the load reports the names
// that lead to none. A .cfg that cannot be read stays one, and its load says why.
std::optional<Kind> kind_of(const fs::path& path) {
    const auto extension = lowered(utf8_string(path.extension()));
    if (extension == ".vstpreset")
        return Kind::preset;
    if (detail::sound_file_name(utf8_string(path.filename())))
        return Kind::sound;
    if (extension != ".cfg" && extension != ".txt")
        return std::nullopt;
    const auto kind = kind_by_text(path);
    return kind || extension == ".txt" ? kind : Kind::configuration;
}
// The kind of the filter that is playing, which can have any ending, or have gone.
Kind kind_playing(const fs::path& path) {
    if (const auto kind = kind_of(path))
        return *kind;
    if (lowered(utf8_string(path.extension())) == ".txt")
        return Kind::list;
    return kind_by_text(path).value_or(Kind::sound);
}

// Digits by their value and letters without regard to case (ASCII, whatever
// the locale), so "Hall 2" comes before "Hall 10".
bool natural_less(std::string_view a, std::string_view b) {
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    const auto folded = [](char c) {
        return static_cast<unsigned char>(c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c);
    };
    const auto number = [&](std::string_view text, std::size_t& at) {
        while (at < text.size() && text[at] == '0')
            ++at;
        const auto from = at;
        while (at < text.size() && digit(text[at]))
            ++at;
        return text.substr(from, at - from);
    };
    std::size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (digit(a[i]) && digit(b[j])) {
            const auto x = number(a, i), y = number(b, j);
            if (x.size() != y.size())
                return x.size() < y.size();
            if (x != y)
                return x < y;
        } else {
            const auto x = folded(a[i++]), y = folded(b[j++]);
            if (x != y)
                return x < y;
        }
    }
    if ((i < a.size()) != (j < b.size()))
        return j < b.size();
    return a < b; // The same but for case or leading zeros: any fixed order.
}

// The visible files of a folder, in order.
std::vector<std::string> files_in(const std::string& path) {
    std::vector<std::string> names;
    std::error_code ec;
    fs::directory_iterator at(utf8_path(path), ec);
    for (; !ec && at != fs::directory_iterator(); at.increment(ec)) {
        std::error_code status;
        auto name = utf8_string(at->path().filename());
        // Not hidden ones, such as the ._ files macOS writes on other disks.
        if (!name.starts_with('.') && at->is_regular_file(status))
            names.push_back(std::move(name));
    }
    if (ec)
        refuse({.problem = "cannot read the folder " + path,
                .cause = "The system did not let this program list its files" +
                         detail::system_words(ec.message()) + ".",
                .fix = "Check that the folder is there and may be opened, or choose a file in it "
                       "with Choose File."});
    std::ranges::sort(names, natural_less);
    return names;
}

// One filter of a folder: a file, or a left and a right one.
struct Filter {
    std::string name, path;
    std::optional<FilePair> pair;
    Kind kind = Kind::sound;
};
// What each filter that a file leads to is made for, read from text and
// sound files' headers alone. Throws as the resolver or the reader does.
std::vector<detail::ListCandidate> made_for(const Filter& f, const detail::SoundFiles& reader) {
    const auto path = utf8_path(f.path);
    if (f.kind == Kind::sound) { // Never tried as text, as its name says what it is.
        const auto file = reader.open(path);
        const auto info = file->info();
        return {{info.sample_rate, info.channels, info.channels, true, file->ambisonic()}};
    }
    std::vector<detail::ListCandidate> found;
    auto quiet = reader;
    quiet.before_read = {}; // Looking is not loading.
    detail::Resolver resolver(
        [&](const detail::Resolver::Leaf& leaf) {
            const auto c = leaf.candidate({});
            found.push_back({c.sample_rate, c.input_channels, c.output_channels, c.sound_file,
                             leaf.audio && leaf.audio->ambisonic()});
            return false;
        },
        {}, {}, detail::Resolver::from(quiet));
    resolver.run(path);
    return found;
}

std::vector<Filter> filters_in(const std::string& directory) {
    const auto names = files_in(directory);
    std::map<std::string, std::size_t> sounds; // By name, letter case aside.
    for (std::size_t i = 0; i < names.size(); ++i)
        if (detail::sound_file_name(names[i]))
            sounds.emplace(lowered(names[i]), i);
    const auto path_of = [&](const std::string& name) {
        return utf8_string(utf8_path(directory) / utf8_path(name));
    };
    std::vector<Filter> filters;
    std::set<std::size_t> taken;
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (taken.contains(i))
            continue;
        const auto kind = kind_of(utf8_path(path_of(names[i])));
        if (!kind)
            continue;
        Filter filter{names[i], path_of(names[i]), std::nullopt, *kind};
        const auto side = detail::side_of(names[i]);
        if (*kind == Kind::sound && side != Side::none)
            if (const auto other = sounds.find(lowered(detail::other_side(names[i])));
                other != sounds.end() && !taken.contains(other->second)) {
                taken.insert(other->second);
                filter.pair = FilePair{filter.path, path_of(names[other->second])};
                if (side == Side::right)
                    std::swap(filter.pair->left, filter.pair->right);
                filter.path = detail::pair_path(*filter.pair);
                filter.name = detail::chosen_name(filter.path);
            }
        filters.push_back(std::move(filter));
    }
    // A pair stands where its own name comes.
    std::ranges::sort(filters, [](const Filter& a, const Filter& b) {
        return a.name == b.name ? a.path < b.path : natural_less(a.name, b.name);
    });
    return filters;
}
// Of `filters`, those of the kind a folder is taken for: its lists where it
// has any, else its .cfg files, else its IR files.
void keep_one_kind(std::vector<Filter>& filters) {
    auto kind = Kind::preset;
    for (const auto& f : filters)
        kind = std::min(kind, f.kind);
    std::erase_if(filters, [&](const Filter& f) { return f.kind != kind; });
}
// `reader` with the pairs of `filters` read as one file each.
detail::SoundFiles with_pairs(const detail::SoundFiles& reader,
                              const std::vector<Filter>& filters) {
    const auto pairs = std::make_shared<std::map<fs::path, FilePair>>();
    for (const auto& f : filters)
        if (f.pair)
            pairs->emplace(utf8_path(f.path), *f.pair);
    if (pairs->empty())
        return reader;
    auto both = reader;
    both.joined = [pairs](const fs::path& path) {
        const auto pair = pairs->find(path);
        return pair == pairs->end() ? std::nullopt : std::optional(pair->second);
    };
    both.open = [pairs, reader](const fs::path& path) {
        const auto pair = pairs->find(path);
        return pair == pairs->end() ? reader.open(path) : open_pair(pair->second, reader);
    };
    return both;
}
// Whether a file says it is one side, has one channel, and stands alone.
bool lone_side(const Filter& f, const std::vector<detail::ListCandidate>& made) {
    return f.kind == Kind::sound && !f.pair && detail::side_of(f.name) != Side::none &&
           made.size() == 1 && made.front().inputs == 1;
}
std::string side_words(const std::string& name, bool other = false) {
    return (detail::side_of(name) == Side::left) != other ? "left" : "right";
}

// The files of a folder taken as one list, by sample rate.
std::vector<fs::path> folder_entries(const std::string& directory, std::vector<Filter> filters,
                                     const detail::SoundFiles& reader) {
    keep_one_kind(filters);
    if (filters.empty() || filters.front().kind == Kind::preset)
        refuse({.problem = directory + ": the folder holds no filter files",
                .cause = "Convolver looks in a folder for a configuration list, .cfg files or IR "
                         "files. It does not look in the folders inside it.",
                .fix = "Choose the folder that holds the files themselves."});
    if (filters.front().kind == Kind::list) {
        std::vector<std::string> lists;
        for (const auto& f : filters)
            lists.push_back(f.name);
        if (lists.size() > 1)
            throw AdvisedError<SeveralFilters>(
                {.problem = directory + ": the folder holds " + std::to_string(lists.size()) +
                            " configuration lists: " + named(lists),
                 .cause = "A folder is loaded as one filter, and each list is one.",
                 .fix = "Choose one of the lists itself, or step through them one at a time."});
        return {utf8_path(filters.front().path)};
    }
    // The names tell how many filters there are, so a large folder of
    // different ones is refused without opening them; the rates are the files' own.
    std::vector<std::string> different;
    for (const auto& f : filters) {
        const auto key = f.pair ? detail::filter_name(name_of(f.pair->left), true)
                                : detail::filter_name(f.name, false);
        if (std::ranges::find(different, lowered(key), lowered) == different.end())
            different.push_back(key);
    }
    if (different.size() > 1) {
        std::ranges::replace(different, std::string(), std::string("one without a name"));
        throw AdvisedError<SeveralFilters>(
            {.problem = directory + ": the folder holds " + std::to_string(different.size()) +
                        " different filters: " + named(different),
             .cause = "A folder is loaded as one filter, with a file for each sample rate, so "
                      "its files' names may differ only in the rate.",
             .fix = "Choose a folder with one filter at several rates, or step through these "
                    "one at a time."});
    }
    struct Entry {
        fs::path path;
        std::string name;
        detail::ListCandidate made;
    };
    std::vector<Entry> entries;
    for (const auto& f : filters) {
        std::vector<detail::ListCandidate> made;
        try {
            made = made_for(f, reader);
        } catch (const std::exception& e) {
            auto why = detail::advice_of(e);
            why.problem = directory + ": cannot read " + f.name + ": " + why.problem;
            if (why.fix.empty())
                why.fix = "Correct the file, or take it out of the folder.";
            refuse(std::move(why));
        }
        if (lone_side(f, made))
            refuse({.problem = directory + ": " + f.name + " has no " + side_words(f.name, true) +
                               " side beside it",
                    .cause = "Its name says that it is the " + side_words(f.name) +
                             " side of a pair, and it has one channel.",
                    .fix = "Add " + detail::other_side(f.name) +
                           " to the folder, or choose the one file itself."});
        entries.push_back({utf8_path(f.path), f.name, made.at(0)});
    }
    const auto order = [](const Entry& e) {
        return std::tuple(e.made.sample_rate, e.made.inputs, e.made.outputs);
    };
    std::ranges::sort(entries, {}, [&](const Entry& e) { return std::tuple(order(e), e.path); });
    const auto same = std::ranges::adjacent_find(entries, {}, order);
    if (same != entries.end()) {
        const auto& made = same->made;
        refuse({.problem = directory + ": " + same->name + " and " + std::next(same)->name +
                           " are both for " + std::to_string(made.sample_rate) + " Hz with " +
                           detail::counts(made.inputs, made.outputs),
                .cause = "Convolver cannot tell which of the two to play.",
                .fix = "Keep one of them in the folder, or choose one file."});
    }
    std::vector<fs::path> paths;
    for (auto& e : entries)
        paths.push_back(std::move(e.path));
    return paths;
}
} // namespace

detail::SoundFiles chosen_reader(const detail::SoundFiles& reader, const std::string& chosen) {
    fs::path path;
    try {
        path = utf8_path(chosen);
    } catch (const std::exception&) {
        return reader; // Refused with its explanation where it is read.
    }
    if (const auto pair = detail::split_pair(chosen); pair && !there(path))
        return with_pairs(reader, {{.name = {}, .path = chosen, .pair = pair}});
    if (!folder(path))
        return reader;
    std::vector<Filter> filters;
    std::vector<fs::path> entries;
    std::exception_ptr refusal;
    auto files = reader;
    try {
        filters = filters_in(chosen);
        files = with_pairs(reader, filters);
        entries = folder_entries(chosen, std::move(filters), files);
    } catch (const std::exception&) {
        refusal = std::current_exception();
    }
    files.entries = [path, entries = std::move(entries),
                     refusal](const fs::path& asked) -> std::optional<std::vector<fs::path>> {
        if (asked != path)
            return std::nullopt;
        if (refusal)
            std::rethrow_exception(refusal);
        return entries;
    };
    return files;
}

namespace {
// Why a filter does not suit the host; empty where it does.
std::string unsuited(const Filter& f, const HostLayout& host, const detail::SoundFiles& reader) {
    std::vector<detail::ListCandidate> made;
    if (f.kind == Kind::preset) {
        const auto state = presets::read_vst3_preset_file(utf8_path(f.path)).state;
        const auto add = [&](const Configuration& c, bool sound_file, bool ambisonic) {
            made.push_back(
                {c.sample_rate, c.input_channels, c.output_channels, sound_file, ambisonic});
        };
        if (state.configuration)
            add(*state.configuration, false, false);
        else if (state.list)
            for (const auto& entry : *state.list)
                add(*entry.filter, entry.sound_file, entry.ambisonic);
        else
            return {}; // A pair of filters to compare, or none: its load decides.
    } else {
        made = made_for(f, reader);
    }
    if (made.empty())
        return {};
    if (lone_side(f, made) && detail::mono_on_each_channel(1, 1, host))
        return "only the " + side_words(f.name) + " side; " + detail::other_side(f.name) +
               " is not beside it";
    if (host.fractional_rate == 0 &&
        detail::pick_entry(made, host.sample_rate, host.inputs, host.outputs))
        return {};
    if (made.size() > 1)
        return "no entry for this track";
    const auto& m = made.front();
    if (m.sample_rate != host.sample_rate || host.fractional_rate != 0)
        return "made for " + std::to_string(m.sample_rate) + " Hz";
    if (detail::b_format_refused(m.sound_file, m.ambisonic, m.inputs, m.outputs, host.inputs,
                                 host.outputs))
        return "an Ambisonics recording";
    return "has " + detail::counts(m.inputs, m.outputs);
}
} // namespace

FolderStep step_in_folder(const std::string& current, bool forward, const ChosenFileCheck& check,
                          const detail::SoundFiles& reader) {
    const auto pair = detail::split_pair(current);
    const bool into = folder(utf8_path(current));
    const auto at = utf8_path(pair ? pair->left : current);
    const auto directory = into ? current : utf8_string(at.parent_path());
    auto filters = filters_in(directory);
    if (into) {
        keep_one_kind(filters);
    } else {
        const auto kind = pair ? Kind::sound : kind_playing(at);
        std::erase_if(filters, [&](const Filter& f) { return f.kind != kind; });
    }
    if (filters.empty())
        refuse({.problem = "there are no other filters to step to in " + directory,
                .cause = into ? "The folder holds no configuration list, .cfg or IR file."
                              : "The folder no longer holds a file of the same kind.",
                .fix = "Choose a file with Choose File."});
    FolderStep step;
    step.count = filters.size();
    step.folder = name_of(directory);
    // Where the file playing is, by either of its names; where it would come
    // if it has gone.
    const auto name = utf8_string(at.filename());
    const auto same = [&](const Filter& f) {
        if (f.pair)
            return f.pair == pair || name == name_of(f.pair->left) ||
                   name == name_of(f.pair->right);
        return f.name == name;
    };
    auto found = into ? filters.end() : std::ranges::find_if(filters, same);
    if (found == filters.end() && !into) // Its name spelled another way, on a disk that allows it.
        found = std::ranges::find_if(filters, [&](const Filter& f) {
            const auto is = [&](const std::string& path) {
                std::error_code ec;
                return fs::equivalent(at, utf8_path(path), ec);
            };
            return f.pair ? is(f.pair->left) || is(f.pair->right) : is(f.path);
        });
    const bool present = found != filters.end();
    const auto place = static_cast<std::size_t>(
        into      ? 0
        : present ? found - filters.begin()
                  : std::ranges::lower_bound(filters, detail::chosen_name(current), natural_less,
                                             &Filter::name) -
                        filters.begin());
    const auto files = with_pairs(reader, filters);
    const auto n = filters.size();
    for (std::size_t k = 0; k < n - (present ? 1 : 0); ++k) {
        const auto i = forward ? (place + (present ? 1 : 0) + k) % n : (place + 2 * n - 1 - k) % n;
        const auto& f = filters[i];
        if (check.settled && check.host) {
            std::string why;
            try {
                why = unsuited(f, *check.host, files);
            } catch (const std::exception&) {
                why.clear(); // Its load says what is wrong.
            }
            if (!why.empty()) {
                step.skipped.push_back({f.name, std::move(why)});
                continue;
            }
        }
        step.path = f.path;
        step.position = i + 1;
        return step;
    }
    if (present)
        step.position = place + 1;
    return step;
}

bool folder_hidden(const std::string& chosen) {
    const auto pair = detail::split_pair(chosen);
    const auto directory = utf8_path(pair ? pair->left : chosen).parent_path();
#ifdef __APPLE__
    // Only a sandbox can let a program read the file and not its folder. In
    // any other, opening the folder could make macOS ask the user about it.
    const char* program = getprogname();
    if (!std::getenv("APP_SANDBOX_CONTAINER_ID") &&
        !(program && std::string_view(program).starts_with("AUHostingService")))
        return false;
#endif
    std::error_code ec;
    const fs::directory_iterator files(directory, ec);
    return detail::access_refused(ec);
}

StepStart step_start(const HostFilter& filter, const std::string& asked) {
    StepStart start{asked, true};
    if (!asked.empty())
        return start;
    start.allowed = step_refusal(filter).empty();
    start.from = filter.accepted().path;
    // Past a file that could not be loaded, rather than to it again.
    if (const auto& refusal = filter.rejection();
        refusal && refusal->request.step.position && !refusal->request.path.empty())
        start.from = refusal->request.path;
    return start;
}

ChosenFile read_step(const StepStart& start, bool forward, const ChosenFileCheck& check,
                     const detail::SoundFiles& reader) {
    const bool into = folder(utf8_path(start.from));
    ChosenFile none{chosen_file_request(start.from), std::nullopt, {}};
    try {
        auto step = step_in_folder(start.from, forward, check, reader);
        if (!step.path.empty()) {
            auto chosen = read_chosen_request(step.path, check, reader);
            chosen.request.step = std::move(step);
            return chosen;
        }
        if (into)
            refuse({.problem = start.from + ": none of its " + std::to_string(step.count) +
                               " filters suits the host",
                    .cause = step.skipped.front().name + " is " + step.skipped.front().reason +
                             (step.count > 1 ? ", for example." : "."),
                    .fix = "Choose a folder with filters made for the host's sample rate and "
                           "channels."});
        none.request.step = std::move(step);
    } catch (const std::exception& e) {
        // Of the folder, not of the file that plays.
        if (!into) {
            const auto pair = detail::split_pair(start.from);
            none.request.path =
                utf8_string(utf8_path(pair ? pair->left : start.from).parent_path());
        }
        none.failure.message = detail::advice_of(e);
    }
    return none;
}

namespace {
// A sound file's rate and channels from its header; none for one that cannot
// be read, whose load says why.
std::optional<AudioInfo> header_of(const std::string& path, const detail::SoundFiles& reader) {
    try {
        return reader.open(utf8_path(path))->info();
    } catch (const std::exception&) {
        return std::nullopt;
    }
}
FilterChoice choose_two(const std::string& one, const std::string& two,
                        const detail::SoundFiles& reader) {
    const auto first = name_of(one), second = name_of(two);
    const auto a = detail::side_of(first), b = detail::side_of(second);
    FilterChoice choice;
    choice.path = a == Side::right && b == Side::left ? detail::pair_path({two, one})
                                                      : detail::pair_path({one, two});
    if (a != Side::none && b != Side::none && a != b)
        return choice;
    const auto x = header_of(one, reader), y = header_of(two, reader);
    if (!x || !y || x->sample_rate != y->sample_rate || x->channels != y->channels ||
        x->channels > 2)
        return choice; // Refused whichever is the left one, so there is nothing to ask.
    choice.title = "Which file is the left side?";
    choice.text = "The names " + first + " and " + second +
                  (a == Side::none && b == Side::none ? " don’t say. " : " don’t settle it. ") +
                  (x->channels == 1 ? "The left side plays on the left channel."
                                    : "The left side holds what the left input sends to both "
                                      "outputs.");
    choice.answers = {{first, detail::pair_path({one, two})},
                      {second, detail::pair_path({two, one})}};
    choice.path.clear();
    return choice;
}
// One file that says it is one side of a pair.
FilterChoice choose_side(const std::string& path, const std::optional<HostLayout>& host,
                         const detail::SoundFiles& reader) {
    FilterChoice choice{.path = path, .title = {}, .text = {}, .answers = {}, .refusal = {}};
    const auto name = name_of(path), other = detail::other_side(name);
    const auto made = header_of(path, reader);
    if (!made)
        return choice;
    const auto beside = utf8_string(utf8_path(path).parent_path() / utf8_path(other));
    const bool present = there(utf8_path(beside));
    const bool stereo = !host || (host->inputs == 2 && host->outputs == 2);
    if (const auto its = present ? header_of(beside, reader) : std::nullopt;
        stereo && its && its->sample_rate == made->sample_rate && its->channels == made->channels &&
        made->channels <= 2) {
        const auto pair =
            detail::side_of(name) == Side::left ? FilePair{path, beside} : FilePair{beside, path};
        choice.title = "Use both files of this pair?";
        choice.text = name + " is the " + side_words(name) + " side of a pair, and " + other +
                      " is beside it. Together they play as one " +
                      (made->channels == 2 ? "true-stereo" : "stereo") + " filter.";
        choice.answers = {{"Use Both", detail::pair_path(pair)}, {"Only This File", path}};
        choice.path.clear();
    } else if (made->channels == 1 && host && detail::mono_on_each_channel(1, 1, *host)) {
        const bool two = host->inputs == 2;
        choice.title = two ? "Play one side on both channels?" : "Play one side on every channel?";
        choice.text = name + " has one channel, its name says it is the " + side_words(name) +
                      " side, and " +
                      (present && stereo ? other + ", beside it, does not match it. "
                       : present ? other + " is beside it. "
                                 : "no " + side_words(name, true) + " side is beside it. ") +
                      (two ? "The left and right channels would both get this one response."
                           : "Every channel would get this one response.");
        choice.answers = {{two ? "Play on Both Channels" : "Play on Every Channel", path}};
        choice.path.clear();
    }
    return choice;
}
} // namespace

FilterChoice choose_filter_files(const std::vector<std::string>& paths,
                                 const std::optional<HostLayout>& host,
                                 const detail::SoundFiles& reader) {
    FilterChoice choice;
    if (paths.empty())
        return choice;
    const auto sound = [](const std::string& path) {
        return detail::sound_file_name(name_of(path)) && !folder(utf8_path(path));
    };
    if (paths.size() == 1) {
        if (sound(paths[0]) && detail::side_of(name_of(paths[0])) != Side::none)
            return choose_side(paths[0], host, reader);
        choice.path = paths[0];
        // A folder's last separator, so that messages name it as any other.
        for (auto path = utf8_path(choice.path); !path.has_filename() && path.has_relative_path();
             path = utf8_path(choice.path))
            choice.path.pop_back();
        return choice;
    }
    if (paths.size() == 2 && sound(paths[0]) && sound(paths[1]))
        return choose_two(paths[0], paths[1], reader);
    choice.refusal = {
        .problem = "only one filter can be loaded at a time",
        .cause = "Several files were chosen together. The only two that make one filter are the "
                 "left and the right IR file of a pair.",
        .fix = "Choose one file, or the two files of a pair."};
    return choice;
}
} // namespace convolver
