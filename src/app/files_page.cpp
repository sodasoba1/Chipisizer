#include "app/files_page.hpp"

#include "platform/music_library.hpp"
#include "platform/paths.hpp"
#include "synth/module_import.hpp"

#include <algorithm>
#include <filesystem>
#include <system_error>
#include <utility>

namespace chipisizer {

using recca::platform::compare_text;
using recca::platform::join_path;
using recca::platform::music_kind;
using recca::platform::MusicKind;
using recca::platform::with_opacity;

namespace {

enum Spot { kUp = 10, kHome, kUse, kRootSpot = 20, kRowSpot = 1000 };
constexpr float kRow = 18.0f;
constexpr Color kWhite{255, 255, 255};
constexpr Color kBlack{0, 0, 0};

bool ends_with(const std::string& text, const std::string& end) {
    return text.size() > end.size() && compare_text(text.substr(text.size() - end.size()), end) == 0;
}
bool has_steps(const std::string& name) { return synth::can_import(name) || synth::can_import_chip(name); }
bool is_sound(const std::string& name) { return ends_with(name, ".patch") || ends_with(name, ".syx"); }

} // namespace

FolderReader::FolderReader(std::string path, std::function<void()> on_thread_start)
    : thread_([this, path = std::move(path), start = std::move(on_thread_start)] {
          if (start) {
              start();
          }
          std::error_code code;
          std::filesystem::directory_iterator each(path, code);
          failed_ = static_cast<bool>(code);
          for (const std::filesystem::directory_iterator end; !code && each != end && !stop_; each.increment(code)) {
              const std::string name = each->path().filename().string();
              if (name.empty() || name[0] == '.') {
                  continue;
              }
              // Only names that say nothing are asked what they are.
              if (music_kind(name) != MusicKind::kNone || is_sound(name)) {
                  items_.push_back({name, false});
                  continue;
              }
              std::error_code status;
              if (each->is_directory(status) && !status) {
                  items_.push_back({name, true});
              }
          }
          std::sort(items_.begin(), items_.end(), [](const Item& a, const Item& b) {
              const int order = compare_text(a.name, b.name);
              return a.folder != b.folder ? a.folder : order != 0 ? order < 0 : a.name < b.name;
          });
          done_ = true;
      }) {}

FolderReader::~FolderReader() {
    stop_ = true;
    thread_.join();
}

void FilesPage::set_places(std::vector<std::string> roots, std::string home) {
    roots_ = std::move(roots);
    home_ = std::move(home);
}

void FilesPage::open() {
    if (path_.empty()) {
        go(home_);
    }
}

void FilesPage::go(const std::string& path) {
    path_ = path;
    // Only a root keeps its / at the end.
    while (path_.size() > 1u && path_.back() == '/' && std::find(roots_.begin(), roots_.end(), path_) == roots_.end()) {
        path_.pop_back();
    }
    items_.clear();
    first_ = 0;
    failed_ = false;
    reader_ = std::make_unique<FolderReader>(path_, on_thread_start);
}

void FilesPage::check() {
    if (reader_ == nullptr || !reader_->done()) {
        return;
    }
    items_ = reader_->take();
    failed_ = reader_->failed();
    reader_.reset();
    const auto found = std::find_if(items_.begin(), items_.end(), [&](const FolderReader::Item& item) { return item.name == came_from_; });
    first_ = found == items_.end() ? 0 : std::max(static_cast<int>(found - items_.begin()) - 4, 0);
    focus_ = kRowSpot + (found == items_.end() ? 0 : static_cast<int>(found - items_.begin()));
    came_from_.clear();
}

bool FilesPage::up() {
    if (std::find(roots_.begin(), roots_.end(), path_) != roots_.end()) {
        return false;
    }
    const std::size_t slash = path_.rfind('/');
    if (slash == std::string::npos) {
        return false;
    }
    const std::string name = path_.substr(slash + 1u);
    std::string parent = path_.substr(0, slash);
    for (const std::string& root : roots_) { // sdmc: is sdmc:/
        parent = parent + "/" == root ? root : parent;
    }
    go(parent.empty() ? "/" : parent);
    came_from_ = name;
    return true;
}

bool FilesPage::back() { return up(); }

int FilesPage::first_focus() const { return kRowSpot; }

float FilesPage::row_height(int id) const { return id >= kRowSpot ? kRow : 0.0f; }

void FilesPage::scroll(int, int rows) {
    first_ = std::clamp(first_ + rows, 0, std::max(static_cast<int>(items_.size()) - shown_, 0));
}

int FilesPage::edge(int id, int down) {
    const int number = id - kRowSpot;
    const int next = number + down;
    if (number < 0 || next < 0 || next >= static_cast<int>(items_.size())
        || (down < 0 ? number > first_ : number < first_ + shown_ - 1)) {
        return -1;
    }
    scroll(id, down);
    return id + down;
}

void FilesPage::use(int number, Act act) {
    if (number < 0 || number >= static_cast<int>(items_.size())) {
        return;
    }
    const FolderReader::Item item = items_[static_cast<std::size_t>(number)];
    const std::string whole = join_path(path_, item.name);
    if (item.folder) {
        if (act == Act::kUse) {
            go(whole);
        } else if (on_folder) {
            on_folder(whole);
        }
    } else if (is_sound(item.name)) {
        if (session_.open_sound_file(whole) && on_sound) {
            on_sound();
        }
    } else if (music_kind(item.name) == MusicKind::kStudio && (act != Act::kUse || importing)) {
        if (on_song) {
            on_song(whole);
        }
    } else if (importing && !has_steps(item.name) && music_kind(item.name) != MusicKind::kStudio) {
        session_.say("THIS KIND HAS NO NOTES TO READ. THE GUIDE SAYS WHICH HAVE");
    } else if (has_steps(item.name) && (act != Act::kUse || importing)) {
        if (on_import) {
            on_import(whole);
        }
    } else if (on_music) {
        on_music(path_, item.name);
    }
}

void FilesPage::act(int id, Act act) {
    if (id >= kRowSpot) {
        use(id - kRowSpot, act);
        return;
    }
    if (id >= kRootSpot && id < kRootSpot + static_cast<int>(roots_.size())) {
        go(roots_[static_cast<std::size_t>(id - kRootSpot)]);
        return;
    }
    switch (id) {
    case kUp: (void)up(); break;
    case kHome: go(home_); break;
    case kUse:
        if (on_folder) {
            on_folder(path_);
        }
        break;
    default: break;
    }
}

std::string FilesPage::help(int id) const {
    if (id == kUse) {
        return "THE JUKEBOX SHOWS ALL MUSIC IN THIS FOLDER AND INSIDE IT, AND REMEMBERS IT";
    }
    const int number = id - kRowSpot;
    if (number >= 0 && number < static_cast<int>(items_.size())) {
        const FolderReader::Item& item = items_[static_cast<std::size_t>(number)];
        return item.folder ? "A: OPEN   X: USE IT IN THE JUKEBOX"
            : is_sound(item.name) ? std::string("A: PLAY IT IN SYNTHS")
            : importing && !has_steps(item.name) && music_kind(item.name) != MusicKind::kStudio ? "THIS KIND HAS NO NOTES TO READ"
            : has_steps(item.name) ? (importing ? "A: OPEN IN REBIRTH" : "A: LISTEN   X: OPEN IN REBIRTH")
            : music_kind(item.name) == MusicKind::kStudio ? "A: LISTEN   X: OPEN IN REBIRTH" : "A: LISTEN";
    }
    return "";
}

void FilesPage::draw(Ui& ui, const Area& area) {
    check();
    constexpr float kBar = 21.0f;
    ui.button({area.x, area.y, 56.0f, kBar}, kUp, "UP", false);
    ui.button({area.x + 60.0f, area.y, 64.0f, kBar}, kHome, "MUSIC", false);
    float x = area.x + 128.0f;
    constexpr float kUseWidth = 120.0f;
    const float use_left = area.x + area.width - kUseWidth;
    // A PC can have many drives; the path needs some room, too.
    const float root_width = std::min(64.0f, (use_left - x - 100.0f) / static_cast<float>(std::max<std::size_t>(roots_.size(), 1u)) - 4.0f);
    for (std::size_t number = 0; number < roots_.size(); ++number) {
        const bool card = roots_[number] == "sdmc:/";
        ui.button({x, area.y, root_width, kBar}, kRootSpot + static_cast<int>(number), card ? "SD CARD" : roots_[number], false);
        x += root_width + 4.0f;
    }
    if (importing) {
        ui.label({use_left, area.y, kUseWidth, kBar}, Font::kSmall, "IMPORT A SONG", ui.theme.second);
    } else {
        ui.button({use_left, area.y, kUseWidth, kBar}, kUse, "USE THIS FOLDER", true);
    }
    (void)ui.canvas.text(x + 4.0f, area.y + kBar / 2.0f, Font::kSmall, ui.canvas.fit(Font::kSmall, path_, use_left - x - 10.0f, true), ui.theme.second);

    const Area box{area.x, area.y + kBar + 5.0f, area.width, area.height - kBar - 5.0f};
    ui.canvas.box(box, 6.0f, with_opacity(kBlack, 0.3f));
    shown_ = std::max(static_cast<int>((box.height - 6.0f) / kRow), 1);
    const int count = static_cast<int>(items_.size());
    first_ = std::clamp(first_, 0, std::max(count - shown_, 0));
    if (count == 0) {
        ui.label(box, Font::kBody, reader_ != nullptr ? "READING THE FOLDER" : failed_ ? "CANNOT READ THIS FOLDER" : "NOTHING TO PLAY IN HERE", ui.theme.dim);
    }
    for (int row = 0; row < shown_ && first_ + row < count; ++row) {
        const FolderReader::Item& item = items_[static_cast<std::size_t>(first_ + row)];
        const Area place{box.x + 4.0f, box.y + 3.0f + static_cast<float>(row) * kRow, box.width - 16.0f, kRow - 1.5f};
        const float middle = place.y + place.height / 2.0f;
        ui.canvas.box(place, 3.0f, with_opacity(item.folder ? ui.theme.second : ui.theme.dim, item.folder ? 0.10f : 0.06f));
        if (item.folder) {
            ui.canvas.box({place.x + 5.0f, middle - 5.0f, 5.0f, 3.0f}, 1.0f, ui.theme.second);
            ui.canvas.box({place.x + 5.0f, middle - 3.5f, 11.0f, 8.0f}, 1.0f, ui.theme.second);
        }
        const std::size_t dot = item.name.rfind('.');
        const std::string suffix = item.folder || dot == std::string::npos ? "" : item.name.substr(dot + 1u);
        (void)ui.canvas.text(place.x + 22.0f, middle, Font::kBody,
                             ui.canvas.fit(Font::kBody, item.folder ? item.name : item.name.substr(0, dot), place.width - 90.0f, false),
                             item.folder ? kWhite : importing && !has_steps(item.name) ? with_opacity(ui.theme.dim, 0.5f) : ui.theme.text);
        ui.canvas.text_right(place.x + place.width - 6.0f, middle, Font::kSmall, suffix, ui.theme.dim);
        ui.place(place, kRowSpot + first_ + row, 3.0f);
    }
    if (count > shown_) {
        const float part = std::max(box.height * static_cast<float>(shown_) / static_cast<float>(count), 12.0f);
        const float at = static_cast<float>(first_) / static_cast<float>(count - shown_);
        ui.canvas.box({box.x + box.width - 8.0f, box.y + at * (box.height - part), 4.0f, part}, 2.0f, ui.theme.second);
    }
}

} // namespace chipisizer
