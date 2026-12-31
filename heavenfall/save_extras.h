#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace saves::extras {
using View = std::string_view;
inline uint16_t Word(View b, size_t i) { return uint8_t(b[i]) | (uint16_t(uint8_t(b[i+1])) << 8); }
inline uint32_t Dword(View b, size_t i) { return Word(b,i) | (uint32_t(Word(b,i+2)) << 16); }

// The snapshot reader builds independently of both the game's runtime and the patch applier.
inline uint32_t Crc(View bytes, uint32_t previous = 0) {
    static constexpr auto table = [] {
        std::array<uint32_t,256> t{};
        for (unsigned i=0; i<t.size(); ++i) {
            uint32_t c = i;
            for (int k=0; k<8; ++k) c = (c>>1) ^ ((c&1) ? 0xedb88320u : 0);
            t[i] = c;
        }
        return t;
    }();
    uint32_t c = ~previous;
    for (unsigned char b : bytes) c = table[(c^b)&255] ^ (c>>8);
    return ~c;
}

// save_extras.md: a previous hunter's bank can be intact. Ownership and the choice of revision
// belong to the game. Here we check the file itself, including the original span of a padded bank.
inline bool Bank(View b, bool user, int slot) {
    if (user ? (b.size()!=0x6000 && b.size()!=0x9000) : b.size()!=0x5000) return false;
    if (!b.starts_with(user ? "HFXU" : "HFXC") || b[6]!=slot) return false;
    int version = Word(b,4), flags = uint8_t(b[7]);
    if (version<1 || version>(user ? 3 : 4)) return false;
    if (user && version<3) b = b.substr(0,0x6000);
    if (user && version==3 && (b.size()!=0x9000 || (flags!=128 && flags!=129) || Word(b,0x45c)>1500)) return false;
    if (!user && version==4 && flags>1) return false;
    auto count = Word(b,0x34);
    return count <= (user ? 2864 : 1536) && Word(b,0x36)<=count && Word(b,0x38)<=(user ? 51 : 0)
        && Dword(b,0x3c)==Crc(b.substr(0x40),Crc(b.substr(0,0x3c)));
}

inline bool Empty(View b) { return b.find_first_not_of('\0')==View::npos; }
// hfkeepN00 stages the replacement of hfkeepN. 01..63 hold further hunters from slot N.
inline bool Numbered(View name) {
    return name.size()==9 && name.starts_with("hfkeep") && name[6]>='1' && name[6]<='3' &&
        name.substr(7).find_first_not_of("0123456789")==View::npos && name.substr(7)<="63";
}
inline bool Kept(View name, View b) {
    if (name.size()!=7) {
        if (!Numbered(name)) return false;
        if (name.ends_with("00")) return true; // An interrupted write is normal here.
    }
    if (b.size()!=0xe000 && !(name.size()==7 && b.size()==0xb000)) return false;
    int slot = name[6]-'0';
    auto user = b.substr(0,b.size()-0x5000), card = b.substr(user.size());
    // Either half can still be free.
    return Empty(user) ? Bank(card,false,slot) : Bank(user,true,slot) && (Empty(card) || Bank(card,false,slot));
}
inline bool Heav(View b, int slot) {
    if (b.size()!=0xa000 || !b.starts_with("HFHV") || Word(b,4)!=1 || b[6]!=slot ||
        Dword(b,12)!=Crc(b.substr(0,12))) return false;
    b.remove_prefix(16);
    while (b.size()>=32 && Word(b,0)) {
        auto size = Dword(b,4);
        if (Word(b,0)>3 || size>b.size()-32 || Dword(b,28)!=Crc(b.substr(32,size),Crc(b.substr(0,28)))) return false;
        auto entries = b.substr(32,size);
        for (unsigned i=0; i<Word(b,2); ++i) {
            if (entries.size()<8) return false;
            size_t length = 8 + ((Word(entries,4)+3u)&~3u);
            if (length>entries.size()) return false;
            entries.remove_prefix(length);
        }
        if (!entries.empty()) return false;
        b.remove_prefix(32+size);
    }
    return Empty(b);
}
inline bool Valid(View name, View b) {
    if (name.starts_with("hfheav")) return Heav(b,name.back()-'0');
    if (name.starts_with("hfkeep")) return Kept(name,b);
    int slot = name[name.size()-2]-'0';
    if (name.starts_with("hfxu") || name.starts_with("hfxc")) return Bank(b,name[3]=='u',slot);
    // Layered Sets, Quest Pool and Shiny Dex checksum just the body.
    if (name.starts_with("hfset") || name.starts_with("hfgqp") || name.starts_with("hfdex")) {
        if (b.size()<0x40 || Word(b,4)!=1 || Word(b,6)!=0x40 || b[0x18]!=slot || Dword(b,12)!=Crc(b.substr(0x40))) return false;
        if (name.starts_with("hfset"))
            return b.size()==0x2000 && b.starts_with("HFLS") && b[26]==40 && b[27]==40 &&
                Word(b,28)==64 && Word(b,30)==32 && Word(b,36)==64 && Word(b,38)==0xa40;
        if (name.starts_with("hfgqp"))
            return b.size()==0x1e000 && b.starts_with("HFGQ") && Word(b,26)==400 &&
                Word(b,28)==0x130 && Word(b,30)==64 && Word(b,36)==50;
        return b.size()==0x800 && b.starts_with("HFDX") && Word(b,26)==256 && Word(b,28)==2 && Word(b,30)==64;
    }
    return true;
}
} // namespace saves::extras
