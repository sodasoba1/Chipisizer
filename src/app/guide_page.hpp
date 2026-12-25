#ifndef CHIPISIZER_APP_GUIDE_PAGE_HPP
#define CHIPISIZER_APP_GUIDE_PAGE_HPP

#include "app/page.hpp"

#include <string>

namespace chipisizer {

// What ReBirth can do and how, in short, and tips.
class GuidePage : public Page {
public:
    explicit GuidePage(Session& session) : Page(session) {}

    void draw(Ui& ui, const Area& area) override;
    void act(int id, Act act) override;
    int first_focus() const override;
    std::string help(int id) const override;
    void drag(std::int64_t finger, int id, Point at) override;

    static int topic_count();
    static int tip_count();
    static const char* tip(int number); // any number

private:
    int topic_ = 0;
    int tip_ = 0;
};

} // namespace chipisizer

#endif // CHIPISIZER_APP_GUIDE_PAGE_HPP
