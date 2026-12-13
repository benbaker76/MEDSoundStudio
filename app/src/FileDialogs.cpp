#include "FileDialogs.h"

#include "App.h"

#include <memory>

namespace files {

namespace {

// SDL keeps pointers to the filters until the dialog answers.
struct Pending {
    std::vector<std::string> names, patterns;
    std::vector<SDL_DialogFileFilter> filters;
    std::function<void(const std::string&)> done;

    Pending(const std::vector<Filter>& f, std::function<void(const std::string&)> d) : done(std::move(d))
    {
        for (const Filter& x : f) {
            names.push_back(x.name);
            patterns.push_back(x.pattern);
        }
        for (size_t i = 0; i < f.size(); i++)
            filters.push_back({names[i].c_str(), patterns[i].c_str()});
    }
};

void SDLCALL Answered(void* user, const char* const* files, int)
{
    std::unique_ptr<Pending> p(static_cast<Pending*>(user));
    if (!files || !files[0])
        return;   // cancelled or failed
    std::string path = files[0];
    auto done = std::move(p->done);
    slint::invoke_from_event_loop([done, path] { done(path); });
}

} // namespace

void Open(const std::vector<Filter>& filters, std::function<void(const std::string&)> done)
{
    auto* p = new Pending(filters, std::move(done));
    SDL_ShowOpenFileDialog(Answered, p, TheApp().window, p->filters.data(), int(p->filters.size()), nullptr, false);
}

void Save(const std::vector<Filter>& filters, const std::string& defaultName,
          std::function<void(const std::string&)> done)
{
    auto* p = new Pending(filters, std::move(done));
    SDL_ShowSaveFileDialog(Answered, p, TheApp().window, p->filters.data(), int(p->filters.size()),
                           defaultName.c_str());
}

} // namespace files
