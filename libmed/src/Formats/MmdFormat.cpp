// The MMD structures' read / write: member by member what MFile::readStruct
// / writeStruct (0x462A50 / 0x462BC0) did with each struct's format string
// (B/C 1 byte, W/S 2 bytes, U 4 bytes, big-endian, packed). No MED address
// of their own: MED called readStruct / writeStruct inline in 0x46C6E0 and
// 0x4A08F0.
#include "med/MmdFormat.h"

#include "med/MFile.h"

namespace med {

// ---- Mmd0Header "UUUWWUBBBBUUUUWWWWSBB" ------------------------------------
void Mmd0Header::read(MFile& f)
{
    id = f.readBE32();
    modlen = f.readBE32();
    song = f.readBE32();
    psecnum = f.readBE16();
    pseq = f.readBE16();
    blockarr = f.readBE32();
    mmdflags = f.readU8();
    for (uint8_t& b : reserved1)
        b = f.readU8();
    smplarr = f.readBE32();
    reserved2 = f.readBE32();
    expdata = f.readBE32();
    reserved3 = f.readBE32();
    pstate = f.readBE16();
    pblock = f.readBE16();
    pline = f.readBE16();
    pseqnum = f.readBE16();
    actplayline = f.readBE16s();
    counter = f.readU8();
    extraSongs = f.readU8();
}

void Mmd0Header::write(MFile& f) const
{
    f.writeBE32(id);
    f.writeBE32(modlen);
    f.writeBE32(song);
    f.writeBE16(psecnum);
    f.writeBE16(pseq);
    f.writeBE32(blockarr);
    f.writeU8(mmdflags);
    for (uint8_t b : reserved1)
        f.writeU8(b);
    f.writeBE32(smplarr);
    f.writeBE32(reserved2);
    f.writeBE32(expdata);
    f.writeBE32(reserved3);
    f.writeBE16(pstate);
    f.writeBE16(pblock);
    f.writeBE16(pline);
    f.writeBE16(pseqnum);
    f.writeBE16s(actplayline);
    f.writeU8(counter);
    f.writeU8(extraSongs);
}

// ---- Mmd0Sample "WWBBBC" ---------------------------------------------------
void Mmd0Sample::read(MFile& f)
{
    rep = f.readBE16();
    replen = f.readBE16();
    midich = f.readU8();
    midipreset = f.readU8();
    svol = f.readU8();
    strans = f.readS8();
}

void Mmd0Sample::write(MFile& f) const
{
    f.writeBE16(rep);
    f.writeBE16(replen);
    f.writeU8(midich);
    f.writeU8(midipreset);
    f.writeU8(svol);
    f.writeS8(strans);
}

// ---- MmdSongCommon "WCBBBBBBBBBBBBBBBBBBBBB" -------------------------------
void MmdSongCommon::read(MFile& f)
{
    deftempo = f.readBE16();
    playtransp = f.readS8();
    flags = f.readU8();
    flags2 = f.readU8();
    tempo2 = f.readU8();
    for (uint8_t& v : trkvol)
        v = f.readU8();
    mastervol = f.readU8();
    numsamples = f.readU8();
}

void MmdSongCommon::write(MFile& f) const
{
    f.writeBE16(deftempo);
    f.writeS8(playtransp);
    f.writeU8(flags);
    f.writeU8(flags2);
    f.writeU8(tempo2);
    for (uint8_t v : trkvol)
        f.writeU8(v);
    f.writeU8(mastervol);
    f.writeU8(numsamples);
}

// ---- Mmd0SongTail: "WW", 256 bytes, MmdSongCommon --------------------------
void Mmd0SongTail::read(MFile& f)
{
    numblocks = f.readBE16();
    songlen = f.readBE16();
    f.read(playseq.data(), int32_t(playseq.size()));
    common.read(f);
}

// ---- Mmd2SongTail "WWUUUWWUUWWBBWC", 223 bytes, MmdSongCommon --------------
void Mmd2SongTail::read(MFile& f)
{
    numblocks = f.readBE16();
    songlen = f.readBE16();
    playseqtable = f.readBE32();
    sectiontable = f.readBE32();
    trackvols = f.readBE32();
    numtracks = f.readBE16();
    numpseqs = f.readBE16();
    trackpans = f.readBE32();
    flags3 = f.readBE32();
    voladj = f.readBE16();
    channels = f.readBE16();
    mixEchoType = f.readU8();
    mixEchoDepth = f.readU8();
    mixEchoLen = f.readBE16();
    mixStereoSep = f.readS8();
    f.skip(int32_t(kPadSize));
    common.read(f);
}

// MED kept this as a 284-byte buffer (zeroed, filled byte-swapped) and wrote
// it with MFile::write(buf, 284): the same bytes.
void Mmd2SongTail::write(MFile& f) const
{
    f.writeBE16(numblocks);
    f.writeBE16(songlen);
    f.writeBE32(playseqtable);
    f.writeBE32(sectiontable);
    f.writeBE32(trackvols);
    f.writeBE16(numtracks);
    f.writeBE16(numpseqs);
    f.writeBE32(trackpans);
    f.writeBE32(flags3);
    f.writeBE16(voladj);
    f.writeBE16(channels);
    f.writeU8(mixEchoType);
    f.writeU8(mixEchoDepth);
    f.writeBE16(mixEchoLen);
    f.writeS8(mixStereoSep);
    const uint8_t pad[kPadSize] = {};
    f.write(pad, int32_t(kPadSize));
    common.write(f);
}

// ---- MmdPlaySeqHeader: char[32], U, U, W ------------------------------------
void MmdPlaySeqHeader::read(MFile& f)
{
    f.read(name.data(), int32_t(name.size()));
    commandOffs = f.readBE32();
    reserved = f.readBE32();
    length = f.readBE16();
}

void MmdPlaySeqHeader::write(MFile& f) const
{
    f.write(name.data(), int32_t(name.size()));
    f.writeBE32(commandOffs);
    f.writeBE32(reserved);
    f.writeBE16(length);
}

// ---- MmdBlockInfo "UUUUUUUUU" ----------------------------------------------
void MmdBlockInfo::read(MFile& f)
{
    hlmask = f.readBE32();
    blockname = f.readBE32();
    blocknamelen = f.readBE32();
    pagetable = f.readBE32();
    cmdexttable = f.readBE32();
    for (uint32_t& r : reserved)
        r = f.readBE32();
}

void MmdBlockInfo::write(MFile& f) const
{
    f.writeBE32(hlmask);
    f.writeBE32(blockname);
    f.writeBE32(blocknamelen);
    f.writeBE32(pagetable);
    f.writeBE32(cmdexttable);
    for (uint32_t r : reserved)
        f.writeBE32(r);
}

// ---- Mmd0Exp "UUWWUUUWWUUBBBBUUUUUUUUU" (76 bytes; `reserved` is not part
// of MED's format) ------------------------------------------------------------
void Mmd0Exp::read(MFile& f)
{
    nextmod = f.readBE32();
    expSmp = f.readBE32();
    sExtEntries = f.readBE16();
    sExtEntrsz = f.readBE16();
    annotxt = f.readBE32();
    annolen = f.readBE32();
    iinfo = f.readBE32();
    iExtEntries = f.readBE16();
    iExtEntrsz = f.readBE16();
    jumpmask = f.readBE32();
    rgbtable = f.readBE32();
    for (uint8_t& c : channelsplit)
        c = f.readU8();
    nInfo = f.readBE32();
    songname = f.readBE32();
    songnamelen = f.readBE32();
    dumps = f.readBE32();
    mmdinfo = f.readBE32();
    mmdrexx = f.readBE32();
    mmdcmd3x = f.readBE32();
    trackinfoOfs = f.readBE32();
    effectinfoOfs = f.readBE32();
}

void Mmd0Exp::write(MFile& f) const
{
    f.writeBE32(nextmod);
    f.writeBE32(expSmp);
    f.writeBE16(sExtEntries);
    f.writeBE16(sExtEntrsz);
    f.writeBE32(annotxt);
    f.writeBE32(annolen);
    f.writeBE32(iinfo);
    f.writeBE16(iExtEntries);
    f.writeBE16(iExtEntrsz);
    f.writeBE32(jumpmask);
    f.writeBE32(rgbtable);
    for (uint8_t c : channelsplit)
        f.writeU8(c);
    f.writeBE32(nInfo);
    f.writeBE32(songname);
    f.writeBE32(songnamelen);
    f.writeBE32(dumps);
    f.writeBE32(mmdinfo);
    f.writeBE32(mmdrexx);
    f.writeBE32(mmdcmd3x);
    f.writeBE32(trackinfoOfs);
    f.writeBE32(effectinfoOfs);
}

// ---- MmdInfo "UWWU" ----------------------------------------------------------
void MmdInfo::read(MFile& f)
{
    next = f.readBE32();
    reserved = f.readBE16();
    type = f.readBE16();
    length = f.readBE32();
}

void MmdInfo::write(MFile& f) const
{
    f.writeBE32(next);
    f.writeBE16(reserved);
    f.writeBE16(type);
    f.writeBE32(length);
}

// ---- MmdMidiCmd3x "BBWUU" --------------------------------------------------
void MmdMidiCmd3x::read(MFile& f)
{
    structVers = f.readU8();
    pad = f.readU8();
    numOfSettings = f.readBE16();
    ctrlrTypes = f.readBE32();
    ctrlrNumbers = f.readBE32();
}

void MmdMidiCmd3x::write(MFile& f) const
{
    f.writeU8(structVers);
    f.writeU8(pad);
    f.writeBE16(numOfSettings);
    f.writeBE32(ctrlrTypes);
    f.writeBE32(ctrlrNumbers);
}

} // namespace med
