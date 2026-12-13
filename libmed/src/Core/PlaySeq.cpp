// PlaySeq (playing sequence) methods classified core.song.
#include "med/Host.h"
#include "med/Song.h"

namespace med {

// 0x434DC0: the name is char[32] in MED (strncpy 31).
void PlaySeq::setName(const std::string& n)
{
    name = n.substr(0, 31);
    host().refreshControl(1088);
}

} // namespace med
