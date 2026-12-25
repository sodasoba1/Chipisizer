#ifndef CHIPISIZER_APP_FILES_PAGE_HPP
#define CHIPISIZER_APP_FILES_PAGE_HPP

#include "app/page.hpp"

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace chipisizer {

// Reads one folder on a thread of its own, because a card can take seconds for it.
class FolderReader {
public:
    struct Item {
        std::string name;
        bool folder;
    };
    FolderReader(std::string path, std::function<void()> on_thread_start);
    ~FolderReader();
    FolderReader(const FolderReader&) = delete;
    FolderReader& operator=(const FolderReader&) = delete;

    bool done() const { return done_; }
    std::vector<Item> take() { return std::move(items_); } // once it is done
    bool failed() const { return failed_; }

private:
    std::atomic<bool> stop_{false};
    std::atomic<bool> done_{false};
    bool failed_ = false;
    std::vector<Item> items_;
    std::thread thread_; // last, because it uses the others
};

// Any folder on the card or the disk, not only the one with the music.
class FilesPage : public Page {
public:
    explicit FilesPage(Session& session) : Page(session) {}

    // roots: where a way up ends, such as sdmc:/
    void set_places(std::vector<std::string> roots, std::string home);
    void go(const std::string& path);
    const std::string& path() const { return path_; }
    std::function<void()> on_thread_start;
    std::function<void(const std::string& folder)> on_folder; // it becomes the music folder
    std::function<void(const std::string& folder, const std::string& file)> on_music;
    std::function<void()> on_sound; // the synth has a sound from a file now
    std::function<void(const std::string& file)> on_song; // a .studio file
    std::function<void(const std::string& file)> on_import; // music with notes, for ReBirth
    bool importing = false; // the page is for choosing one of those

    void draw(Ui& ui, const Area& area) override;
    void act(int id, Act act) override;
    float row_height(int id) const override;
    void scroll(int id, int rows) override;
    int edge(int id, int down) override;
    bool back() override;
    int first_focus() const override;
    int take_focus() override { return std::exchange(focus_, -1); }
    std::string help(int id) const override;
    void open() override;

private:
    std::vector<std::string> roots_;
    std::string home_;
    std::string path_;
    std::string came_from_; // the folder to put the cursor on
    std::unique_ptr<FolderReader> reader_;
    std::vector<FolderReader::Item> items_;
    bool failed_ = false;
    int first_ = 0;
    int shown_ = 1;
    int focus_ = -1;

    void check();
    bool up();
    void use(int number, Act act);
};

} // namespace chipisizer

#endif // CHIPISIZER_APP_FILES_PAGE_HPP
