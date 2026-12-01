// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <cdal/ids.h>
#include <cdal/hooks.h>
#include <cstdint>
#include <cstring>
#include <string>
namespace bsx {
class Loader;
inline constexpr std::uint32_t cosave_ids[]{CDAL_ID_SaveCatalogue_WriteSlot,CDAL_ID_SaveDataFileHandler_WriteSlot,
    CDAL_ID_SaveDataFileHandler_DeleteSlot,CDAL_ID_SaveDataFileHandler_WriteSlot_AfterPublishMove,
    CDAL_ID_pa_GamePlaySaveDataFileHandler_Steam_vftable,CDAL_ID_SaveDataFileHandler_RootPath,
    CDAL_ID_SaveRecord_SlotName,CDAL_ID_SaveRecord_PendingWriteCount,CDAL_ID_SaveGame_LoadSlot,
    CDAL_ID_SaveGame_LoadSlot_AfterQueueCall,CDAL_ID_SaveGame_EffectiveSlot,CDAL_ID_SaveGame_LocalMode,
    CDAL_ID_SaveDataFileHandler_ReadFiles};
inline const char* cosave_contract(bool matched, bool& legacy,
    decltype(&cdal_build_supports) supports = cdal_build_supports,
    decltype(&cdal_address) address = cdal_address,
    decltype(&cdal_read_original) original = cdal_read_original) {
    if(!matched) return "co-save contracts not checked";
    for(auto id:cosave_ids) if(!supports(id,0)) return "co-save contracts not checked";
    unsigned char shape[7]{};
    if(original(address(CDAL_ID_SaveDataFileHandler_WriteSlot)+0x24,shape,sizeof shape,nullptr)!=CDAL_OK)
        return "co-save writer register witness unreadable";
    legacy=!std::memcmp(shape,"\x00\x4c\x8b\xfa\x4c\x8b\xe9",7);
    if(!legacy && std::memcmp(shape,"\x4c\x8b\xe2\x4c\x8b\xe9",6))
        return "co-save writer register witness differs";
    return nullptr;
}
// Installs process-lifetime CDAL observers. Empty result means available.
std::string enable_cosave(Loader&);
}
