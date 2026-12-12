// SPDX-License-Identifier: GPL-3.0
#include <SKSE/Impl/PCH.h>
#include "Runtime.h"
#include <RE/B/BSInputEventQueue.h>
#include <iostream>

namespace {
using Queue = RE::BSInputEventQueue;
static_assert(sizeof(Queue)==0x20);
static_assert(sizeof(RE::ButtonEvent)==0x30 && sizeof(RE::MouseMoveEvent)==0x30);
static_assert(sps::supported({1,5,97}) && sps::supported({1,6,640}) &&
              sps::supported({1,6,1170}) && sps::supported({1,6,1179}) &&
              sps::supported({1,7,104}));
static_assert(!sps::supported({1,4,15}) && !sps::supported({1,5,80}) &&
              !sps::supported({1,6,678}) && !sps::supported({1,6,1170,1}) &&
              !sps::supported({1,7,105}));

// Only exercise the queue layout. Event constructors require a running game.
template<std::size_t Head>
bool checkQueue(std::size_t dataOffset) {
    struct Fixture : Queue {
        std::array<std::byte,Head-sizeof(Queue)> storage{};
        RE::InputEvent* head{};
        RE::InputEvent* tail{};
    } q{};
    if (&q.GetQueueHead()!=&q.head || &q.GetQueueTail()!=&q.tail ||
        reinterpret_cast<std::uintptr_t>(&q.GetRuntimeData())-
            reinterpret_cast<std::uintptr_t>(&q)!=dataOffset) return false;
    q.buttonEventCount=3;
    q.mouseEventCount=1;
    q.ClearInputQueue();
    return !q.buttonEventCount && !q.mouseEventCount && !q.head && !q.tail;
}

bool checkAddresses(const std::filesystem::path& folder, REL::Version version) {
    const auto prefix=REL::Module::IsSE() ? L"version-" : L"versionlib-";
    const auto file=folder/(prefix+version.wstring()+L".bin");
    if (!std::filesystem::is_regular_file(file) ||
        !REL::IDDB::inject(file.wstring(),version)) return false;
    // The singleton and string IDs used by the pinned CommonLib. Resolve
    // offsets only, never follow game pointers in this process.
    constexpr std::array ids{
        REL::RelocationID(516574,402776), // BSInputDeviceManager
        REL::RelocationID(520856,407374), // BSInputEventQueue
        REL::RelocationID(517043,403551), // MenuCursor
        REL::RelocationID(514178,400327), // UI
        REL::RelocationID(516458,402638), // UserEvents
        REL::RelocationID(514642,400802), // PlayerCamera
        REL::RelocationID(517014,403521), // PlayerCharacter
        REL::RelocationID(67819,69161),   // BSFixedString::ctor8
        REL::RelocationID(67847,69192)    // BSStringPool::Entry::release8
    };
    const auto keyboard=RE::VTABLE_BSWin32KeyboardDevice[0].offset();
    if (!keyboard || !std::ranges::all_of(ids,[](auto id){ return id.offset()!=0; })) return false;
    std::cout<<" keyboard=0x"<<std::hex<<keyboard<<std::dec<<" ids="<<ids.size()+1;
    REL::IDDB::reset();
    return true;
}
}

int wmain(int argc,wchar_t** argv) {
    if (argc>2 || !std::ranges::is_sorted(sps::runtimes) ||
        std::ranges::adjacent_find(sps::runtimes)!=sps::runtimes.end()) return 1;
    for (auto version:sps::runtimes) {
        std::cout<<version.string(".")<<std::flush;
        if (!REL::Module::mock(version) || REL::Module::IsSE()!=(version.minor()==5) ||
            REL::Module::IsAE()!=(version.minor()>=6)) return 1;
        const bool newer=version.minor()>=7;
        if (!(newer ? checkQueue<0x558>(0x28) : checkQueue<0x380>(0x20))) return 1;
        std::cout<<(newer ? " queue=0x558" : " queue=0x380");
        if (argc==2 && !checkAddresses(argv[1],version)) {
            std::cerr<<" Address Library check failed\n";
            return 1;
        }
        std::cout<<" OK\n";
    }
    std::cout<<sps::runtimes.size()<<" runtime layouts passed"
             <<(argc==2 ? " with Address Library\n" : " (Address Library skipped)\n");
}
