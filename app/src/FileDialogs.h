// File choosers (MED's FileReq, GetOpenFileName / GetSaveFileName, 0x460C50..)
// through SDL3's file dialogs. The answer comes back on the UI thread.
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace files {

struct Filter {
    std::string name;      // "MED modules"
    std::string pattern;   // "med;mmd0" ("*": all)
};

void Open(const std::vector<Filter>& filters, std::function<void(const std::string&)> done);
void Save(const std::vector<Filter>& filters, const std::string& defaultName,
          std::function<void(const std::string&)> done);

// The same with the filter the user chose (OPENFILENAME's nFilterIndex:
// 1-based; `defaultFilter` when the platform's chooser does not say) and a
// starting folder (FileReq's remembered directory; "" = the platform's).
using DoneWithFilter = std::function<void(const std::string& path, int filterIndex)>;
void Open(const std::vector<Filter>& filters, const std::string& folder, int defaultFilter, DoneWithFilter done);
void Save(const std::vector<Filter>& filters, const std::string& defaultPath, int defaultFilter, DoneWithFilter done);

} // namespace files
