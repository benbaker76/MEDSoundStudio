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
// Choosers that always answer: the paths chosen (several when `many`), none
// when cancelled (for callers that wait for the answer, as HighLife's
// editor does). On the web a cancelled picker may never answer.
void OpenFiles(const std::vector<Filter>& filters, bool many, std::function<void(std::vector<std::string>)> done);
void SaveFile(const std::vector<Filter>& filters, const std::string& defaultName,
              std::function<void(std::string)> done);   // "" when cancelled

} // namespace files
