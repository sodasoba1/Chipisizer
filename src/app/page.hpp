#ifndef CHIPISIZER_APP_PAGE_HPP
#define CHIPISIZER_APP_PAGE_HPP

#include "app/session.hpp"
#include "app/ui.hpp"

#include <SDL.h>

#include <cstdint>

namespace chipisizer {

// A page of the instrument.  The program holds the lock of the sound while it calls one.
class Page {
public:
    explicit Page(Session& session) : session_(session) {}
    virtual ~Page() = default;
    Page(const Page&) = delete;
    Page& operator=(const Page&) = delete;

    // Between the header and the footer
    virtual void draw(Ui& ui, const Area& area) = 0;
    // The things on it, by their numbers.
    virtual void act(int id, Act act) = 0;
    virtual void change(int, int /*amount*/) {}
    // Whether a finger changes it by moving, instead of using it when it leaves.
    virtual bool is_value(int) const { return false; }
    // How far a finger moves for one more, in layout units.
    virtual float distance(int) const { return 16.0f; }
    // Whether a tap on the left or right half of a value changes it, instead of act().
    virtual bool taps_change(int) const { return true; }
    // For things that sound or are painted as soon as a finger touches them.  finger: a number
    // for each.  at: 0..1 in the thing.  Returns false if it is not one of those.
    virtual bool down(std::int64_t /*finger*/, int, Point /*at*/) { return false; }
    // The finger goes on, maybe over another thing; id is -1 between them.
    virtual void drag(std::int64_t, int, Point) {}
    virtual void up(std::int64_t) {}
    // Whether A lets the directions change it, until A or B.
    virtual bool grabs(int id) const { return is_value(id) && taps_change(id); }
    // Whether left and right change it at once, without A.
    virtual bool slides(int) const { return false; }
    // For rows of a list: how high one is, so that a finger can move it; 0 for all others.
    virtual float row_height(int) const { return 0.0f; }
    virtual void scroll(int, int /*rows*/) {}
    // Up or down (-1, 1) from a thing, where the page brings something else into sight.
    // Returns where the cursor goes then, or -1 if nothing special happens.
    virtual int edge(int, int /*down*/) { return -1; }
    // Where the page itself wants the cursor, once; -1 for nowhere.
    virtual int take_focus() { return -1; }
    // The page appears
    virtual void open() {}
    // B: false if there is nothing to close here.
    virtual bool back() { return false; }
    virtual int first_focus() const = 0;
    // A line of help for the thing under the cursor
    virtual std::string help(int) const { return ""; }
    // Keys of a PC that play notes or drums.  True if this one does.
    virtual bool play_key(SDL_Keycode, bool /*pressed*/) { return false; }

protected:
    Session& session_;
};

} // namespace chipisizer

#endif // CHIPISIZER_APP_PAGE_HPP
