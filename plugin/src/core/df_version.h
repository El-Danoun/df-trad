// Addresses of the hooked functions, for Dwarf Fortress 0.53.18 (Steam, win64)
// Taken from the offsets published by dfint (dfint/update-data), to update on every
// DF version (see README, "New DF version")
#pragma once

#include <cstdint>

namespace trad::df_version {

constexpr const char *kName = "0.53.18 steam win64";
constexpr uint32_t kTimestamp = 0x6B22816C; // PE timestamp of Dwarf Fortress.exe

constexpr uintptr_t kAddst = 0xAF6470;     // graphicst::addst(const string&, justification, int space)
constexpr uintptr_t kAddstTop = 0xAF6550;  // graphicst::top_addst
constexpr uintptr_t kAddstFlag = 0xAF6380; // addst + sflag (tabs, buttons)
constexpr uintptr_t kStringAssign = 0x70E90; // dfint: string_copy_n
constexpr uintptr_t kStringAppend = 0x70FD0; // dfint: string_append_n
constexpr uintptr_t kStringCtor = 0x697B0;   // dfint: std_string_ctor

} // namespace trad::df_version
