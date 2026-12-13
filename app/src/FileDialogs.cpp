#include "FileDialogs.h"

#include "App.h"
#include "platform/Web.h"

#include <memory>

namespace files {

namespace {

// SDL keeps pointers to the filters until the dialog answers.
struct Pending {
    std::vector<std::string> names, patterns;
    std::vector<SDL_DialogFileFilter> filters;
    DoneWithFilter done;
    int defaultFilter = 1;

    Pending(const std::vector<Filter>& f, DoneWithFilter d, int def) : done(std::move(d)), defaultFilter(def)
    {
        for (const Filter& x : f) {
            names.push_back(x.name);
            patterns.push_back(x.pattern);
        }
        for (size_t i = 0; i < f.size(); i++)
            filters.push_back({names[i].c_str(), patterns[i].c_str()});
    }
};

[[maybe_unused]] void SDLCALL Answered(void* user, const char* const* files, int filter)
{
    std::unique_ptr<Pending> p(static_cast<Pending*>(user));
    if (!files || !files[0])
        return;   // cancelled or failed
    std::string path = files[0];
    const int index = filter >= 0 ? filter + 1 : p->defaultFilter;
    auto done = std::move(p->done);
    slint::invoke_from_event_loop([done, path, index] { done(path, index); });
}

DoneWithFilter PathOnly(std::function<void(const std::string&)> done)
{
    return [done = std::move(done)](const std::string& path, int) { done(path); };
}

} // namespace

void Open(const std::vector<Filter>& filters, std::function<void(const std::string&)> done)
{
    Open(filters, std::string(), 1, PathOnly(std::move(done)));
}

void Save(const std::vector<Filter>& filters, const std::string& defaultName,
          std::function<void(const std::string&)> done)
{
    Save(filters, defaultName, 1, PathOnly(std::move(done)));
}

#ifdef __EMSCRIPTEN__
// The browser's choosers: Open picks a file from the computer (copied into
// the browser's folder first); Save writes into /med/Songs and hands the
// file to the browser as a download.
namespace {
std::string Accept(const std::vector<Filter>& filters)
{
    std::string accept;
    for (const Filter& f : filters) {
        size_t a = 0;
        while (a <= f.pattern.size()) {
            size_t b = f.pattern.find(';', a);
            if (b == std::string::npos)
                b = f.pattern.size();
            const std::string ext = f.pattern.substr(a, b - a);
            if (ext == "*")
                return "";
            if (!ext.empty())
                accept += (accept.empty() ? "." : ",.") + ext;
            a = b + 1;
        }
    }
    return accept;
}
} // namespace

void Open(const std::vector<Filter>& filters, const std::string&, int defaultFilter, DoneWithFilter done)
{
    web::PickFile(Accept(filters), [done = std::move(done), defaultFilter](const std::string& path) {
        slint::invoke_from_event_loop([done, path, defaultFilter] { done(path, defaultFilter); });
    });
}

void Save(const std::vector<Filter>&, const std::string& defaultPath, int defaultFilter, DoneWithFilter done)
{
    std::string name = defaultPath.substr(defaultPath.find_last_of("/\\") + 1);
    if (name.empty())
        name = "Untitled.med";
    const std::string path = std::string(web::SongsDir()) + "/" + name;
    done(path, defaultFilter);
    web::SyncFS();
    web::Download(path);
}
#else
void Open(const std::vector<Filter>& filters, const std::string& folder, int defaultFilter, DoneWithFilter done)
{
    auto* p = new Pending(filters, std::move(done), defaultFilter);
    SDL_ShowOpenFileDialog(Answered, p, TheApp().window, p->filters.data(), int(p->filters.size()),
                           folder.empty() ? nullptr : folder.c_str(), false);
}

void Save(const std::vector<Filter>& filters, const std::string& defaultPath, int defaultFilter, DoneWithFilter done)
{
    auto* p = new Pending(filters, std::move(done), defaultFilter);
    SDL_ShowSaveFileDialog(Answered, p, TheApp().window, p->filters.data(), int(p->filters.size()),
                           defaultPath.empty() ? nullptr : defaultPath.c_str());
}

#endif

} // namespace files
