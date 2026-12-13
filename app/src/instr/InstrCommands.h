// The cmd_* functions of ui.instr's windows (MED's app module), registered
// as commands at start-up.
#pragma once

namespace instr {

// 0x448930: command 40045
void CmdInstrumentList();
// 0x4486B0: commands 40058, 40106
void CmdInstrumentPool();
// 0x4487B0: commands 40080, 40105
void CmdInstrumentParams();
// 0x44A3B0: command 40310
void CmdHighlifeEditor();

} // namespace instr
