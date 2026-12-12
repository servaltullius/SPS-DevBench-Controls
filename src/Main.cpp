// SPDX-License-Identifier: GPL-3.0
#include "Plan.h"
#include "Runtime.h"
#include "DevBenchAPI.h"
#include <RE/B/BSInputDeviceManager.h>
#include <RE/B/BSInputEventQueue.h>
#include <RE/B/BSWin32KeyboardDevice.h>
#include <RE/T/ThirdPersonState.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <condition_variable>

namespace sps {
using Clock = std::chrono::steady_clock;
using Ms = std::chrono::milliseconds;
using Queue = RE::BSInputEventQueue;
using Time = Clock::time_point;
struct Hold { Time begin, end; };
struct Work {
    Plan plan;
    size_t index = 0;
    Time next, deadline;
    bool done = false;
    std::string error;
    Json state;
};
std::mutex guard;
std::condition_variable wake;
std::shared_ptr<Work> work;
std::map<int,Hold> held;
std::string owner;
Time lastPoll{};
unsigned host=0;
std::string runtime, pluginVersion;
const char* inputState="waiting for SKSE input initialization";
bool installed=false, releasing=false;
std::uint64_t polls=0;
const Json actions={"capabilities","status","move","click","drag","wheel","look","tap","chord","down","up","releaseAll","sequence","wait"};

BOOL CALLBACK selectWindow(HWND w, LPARAM ptr) {
    DWORD pid=0;
    ::GetWindowThreadProcessId(w,&pid);
    if(pid!=::GetCurrentProcessId() || !::IsWindowVisible(w) || ::GetWindow(w,GW_OWNER)) return TRUE;
    RECT rc{};
    if(!::GetClientRect(w,&rc) || rc.right<=0 || rc.bottom<=0) return TRUE;
    *reinterpret_cast<HWND*>(ptr)=w;
    return FALSE;
}
HWND gameWindow() {
    HWND w=nullptr;
    ::EnumWindows(selectWindow,reinterpret_cast<LPARAM>(&w));
    return w;
}

// Only accessed on the input thread. Capture actual presentation state on demand.
Json snapshot() {
    Json j=Json::object();
    if(auto* c=RE::MenuCursor::GetSingleton()) {
        auto& d=c->GetRuntimeData();
        j["cursor"]={d.cursorPosX,d.cursorPosY,d.screenWidthX,d.screenWidthY};
    }
    if(auto* c=RE::PlayerCamera::GetSingleton(); c && c->currentState && c->cameraRoot) {
        auto& t=c->cameraRoot->world;
        j["camera"]={{"id",int(c->currentState->id)},{"position",{t.translate.x,t.translate.y,t.translate.z}},
            {"forward",{t.rotate.entry[0][1],t.rotate.entry[1][1],t.rotate.entry[2][1]}}};
        if(c->currentState->id==RE::CameraState::kThirdPerson) {
            auto* state=static_cast<RE::ThirdPersonState*>(c->currentState.get());
            j["camera"]["zoom"]=state->currentZoomOffset;
            j["camera"]["targetZoom"]=state->targetZoomOffset;
        }
    }
    if(auto* p=RE::PlayerCharacter::GetSingleton()) {
        const auto pos=p->GetPosition();
        j["player"]={{"yaw",p->GetAngleZ()},{"pitch",p->GetAngleX()},{"position",{pos.x,pos.y,pos.z}}};
    }
    return j;
}

void finish(const char* error=nullptr) {
    if(!work) return;
    if(error) {
        work->error=error;
        releasing=!held.empty();
    }
    work->done=true;
    work.reset();
    wake.notify_all();
}
void emit(Queue& q,int k,float value,float age) {
    static const auto* empty=new RE::BSFixedString("");
    q.AddButtonEvent(k>=256 ? RE::INPUT_DEVICE::kMouse : RE::INPUT_DEVICE::kKeyboard,
        0,std::uint32_t(k>=256 ? k-256 : k),value,age,*empty);
}
float age(Time now,Time begin) {
    return std::max(0.001f,std::chrono::duration<float>(now-begin).count());
}

bool mouse(Queue& q,const Step& step) {
    auto* ui=RE::UI::GetSingleton();
    auto* events=RE::UserEvents::GetSingleton();
    if(!events || !ui) { finish("UI unavailable"); return false; }
    const bool menu=ui->IsMenuOpen(RE::CursorMenu::MENU_NAME);
    if((menu || step.op==Op::look) && q.mouseEventCount>=Queue::MAX_MOUSE_EVENTS) return false;
    if(step.op==Op::look) {
        if(menu) { finish("close the cursor menu before look"); return false; }
        q.AddMouseMoveEvent(step.x,step.y,events->look);
    } else {
        auto* cursor=RE::MenuCursor::GetSingleton();
        RECT rc{};
        if(!cursor || !::GetClientRect(gameWindow(),&rc) || step.x>=rc.right || step.y>=rc.bottom) {
            finish("cursor unavailable or window size changed"); return false;
        }
        auto& d=cursor->GetRuntimeData();
        d.cursorPosX=float(step.x)*d.screenWidthX/rc.right;
        d.cursorPosY=float(step.y)*d.screenWidthY/rc.bottom;
        if(menu) q.AddMouseMoveEvent(0,0,events->cursor);
    }
    return true;
}

void poll(Queue& q) {
    std::lock_guard lock(guard);
    const auto now=Clock::now();
    if(!polls++) logs::info("first input poll, ready");
    lastPoll=now;
    if(!work && held.empty()) return;
    if(work && now>=work->deadline) finish("input deadline exceeded");
    const Step* step=nullptr;
    if(work && now>=work->next) {
        if(work->index==work->plan.steps.size()) {
            if(work->index==0) work->state=snapshot();
            finish();
        } else step=&work->plan.steps[work->index];
    }
    if(step && step->op==Op::release) releasing=true;
    for(auto it=held.begin();it!=held.end();) {
        const bool up=releasing || now>=it->second.end;
        if(up && q.buttonEventCount<Queue::MAX_BUTTON_EVENTS) {
            emit(q,it->first,0.f,age(now,it->second.begin));
            it=held.erase(it);
        } else ++it;
    }
    if(held.empty()) { releasing=false; owner.clear(); }
    if(releasing) return;
    // Reserve enough slots for all existing holds and any new press. Never
    // advance a step on a full queue, including the single mouse-move slot.
    if(q.buttonEventCount+held.size()+(step && (step->op==Op::down || step->op==Op::wheel)) > Queue::MAX_BUTTON_EVENTS)
        return;
    int upKey=step && step->op==Op::up ? step->x : -1;
    for(auto& [k,h]:held) if(k!=upKey) emit(q,k,1.f,age(now,h.begin));
    if(!step) return;
    const auto s=*step;
    switch(s.op) {
    case Op::down:
        owner=work->plan.owner;
        held.emplace(s.x,Hold{now,now+Ms(s.y)});
        emit(q,s.x,1.f,0.f);
        break;
    case Op::up:
        if(!held.contains(s.x)) { finish("hold already expired"); return; }
        emit(q,s.x,0.f,age(now,held.at(s.x).begin));
        held.erase(s.x);
        if(held.empty()) owner.clear();
        break;
    case Op::wheel: emit(q,256+s.x,1.f,0.f); break;
    case Op::look:
    case Op::move: if(!mouse(q,s)) return; break;
    default: break;
    }
    ++work->index;
    work->next=now+Ms(s.delay);
}

Json execute(const Json& args) {
    const std::string action=args.at("action");
    auto w=gameWindow();
    RECT rc{};
    if(w) ::GetClientRect(w,&rc);
    std::unique_lock lock(guard);
    const auto now=Clock::now();
    const bool ready=installed && polls && now-lastPoll<3s;
    const char* reason=ready ? "ready" : (polls ? "input polls stopped" : inputState);
    Json result={{"ok",true},{"version",pluginVersion},{"contract",1},{"devbenchBuild",host},{"ready",ready},
        {"runtime",runtime},{"readiness",reason},
        {"installed",installed},{"busy",bool(work)||releasing},{"pid",::GetCurrentProcessId()},
        {"client",{rc.right,rc.bottom}},{"focused",w && w==::GetForegroundWindow()}};
    auto keys=[&]{
        result["held"]=Json::array();
        for(auto& [k,h]:held) result["held"].push_back(k);
        result["polls"]=polls;
        result["owner"]=owner;
    };
    if(action=="capabilities") {
        keys();
        result["actions"]=actions;
        result["wheel"]="steps +up / -down";
        result["look"]="dx/dy in relative mouse counts, optional durationMs";
        return result;
    }
    require(ready,reason);
    if(action=="releaseAll") {
        validateFields(args,false);
        finish("interrupted by releaseAll");
    } else require(!work && !releasing,"busy, check capabilities");
    auto job=std::make_shared<Work>();
    if(action!="status") {
        std::set<int> keysDown;
        for(auto& [k,h]:held) keysDown.insert(k);
        job->plan=compile(args,rc.right,rc.bottom,keysDown);
        require(held.empty() || owner==job->plan.owner || action=="releaseAll","holds belong to another owner");
    }
    job->next=now;
    job->deadline=now+Ms(job->plan.duration)+5s;
    work=job;
    if(!wake.wait_until(lock,job->deadline,[&]{return job->done;})) finish("input timed out");
    if(!job->error.empty()) { result["ok"]=false; result["error"]=job->error; }
    if(!job->state.is_null()) result["state"]=job->state;
    result["completed"]=job->index;
    keys();
    return result;
}
void callback(void*,const char* raw,void* sink,DevBenchAPI::WriteFn write) noexcept {
    try {
        auto out=execute(Json::parse(raw ? raw : "{}")).dump();
        write(sink,out.c_str());
    } catch(const std::exception& e) {
        auto error=Json{{"ok",false},{"error",e.what()}}.dump(-1,' ',false,Json::error_handler_t::replace);
        write(sink,error.c_str());
    } catch(...) { write(sink,"{\"ok\":false,\"error\":\"input error\"}"); }
}

struct DevicePoll {
    static void thunk(RE::BSWin32KeyboardDevice* device,float delta) {
        previous(device,delta);
        if(auto* q=Queue::GetSingleton()) {
            try { poll(*q); }
            catch(...) { std::lock_guard lock(guard); finish("engine input failed"); }
        }
    }
    static inline REL::Relocation<decltype(thunk)> previous;
    static void install() {
        if(installed) return;
        auto* devices=RE::BSInputDeviceManager::GetSingleton();
        auto* keyboard=devices ? devices->GetKeyboard() : nullptr;
        REL::Relocation<std::uintptr_t> table{RE::VTABLE_BSWin32KeyboardDevice[0]};
        if(!keyboard) { inputState="no keyboard device"; return; }
        if(*reinterpret_cast<const std::uintptr_t*>(keyboard)!=table.address()) {
            inputState="unexpected keyboard device"; return;
        }
        // BSIInputDevice::Poll(float) is slot 02 on both flat runtimes.
        constexpr size_t pollSlot=2;
        const auto target=reinterpret_cast<const std::uintptr_t*>(table.address())[pollSlot];
        if(!target || target==reinterpret_cast<std::uintptr_t>(&thunk)) {
            inputState="invalid keyboard poll target"; return;
        }
        previous=target;
        table.write_vfunc(pollSlot,thunk);
        installed=true;
        inputState="waiting for first keyboard poll";
    }
};
Json descriptor() {
    Json properties;
    properties["action"]={{"type","string"},{"enum",actions}};
    for(auto name:{"x","y","toX","toY","dx","dy","steps","intervalMs","durationMs","maxHoldMs"})
        properties[name]={{"type","integer"}};
    for(auto name:{"button","owner"}) properties[name]={{"type","string"}};
    properties["key"]={{"type",{"string","integer"}}};
    properties["keys"]={{"type","array"},{"items",properties["key"]}};
    properties["events"]={{"type","array"},{"items",{{"type","object"}}}};
    return {{"description","SPS keyboard and mouse. Start with capabilities or status. look dx/dy relative counts, wheel steps (+up/-down), move/click x,y client pixels, drag x,y,toX,toY. tap/down/up key DIK or mouse1..8. chord keys, durationMs. sequence events array of actions with balanced down/up. releaseAll resets SPS holds."},
        {"inputSchema",{{"type","object"},{"required",{"action"}},{"properties",properties}}},{"readOnly",false}};
}
void message(SKSE::MessagingInterface::Message* msg) {
    using M=SKSE::MessagingInterface;
    try {
        if(msg->type==M::kPostPostLoad) {
            auto* api=DevBenchAPI::GetDevBenchInterface001();
            if(!api) { logs::warn("DevBench API 001 unavailable, inactive"); return; }
            host=api->GetBuildNumber();
            bool added=api->RegisterTool("sps_input",descriptor().dump().c_str(),callback,nullptr);
            logs::info("DevBench build {}, registered sps_input, new={}",host,added);
        } else if(msg->type==M::kInputLoaded && host) {
            std::lock_guard lock(guard);
            DevicePoll::install();
            logs::info("keyboard poll installed={} ({})",installed,inputState);
        } else if(msg->type==M::kPreLoadGame || msg->type==M::kNewGame || msg->type==M::kPostLoadGame) {
            std::lock_guard lock(guard);
            finish("load transition");
            releasing=!held.empty();
        }
    } catch(const std::exception& e) { logs::error("initialization: {}",e.what()); }
}
}
SKSEPluginLoad(const SKSE::LoadInterface* skse) {
    if(!skse || skse->IsEditor()) return false;
    SKSE::Init(skse);
    if(auto dir=SKSE::log::log_directory()) {
        auto sink=std::make_shared<spdlog::sinks::basic_file_sink_mt>((*dir/"SPSControls.log").string(),true);
        auto log=std::make_shared<spdlog::logger>("SPSControls",sink);
        log->flush_on(spdlog::level::info);
        spdlog::set_default_logger(log);
    }
    const auto version=REL::Module::get().version();
    const auto build=SKSE::GetPluginVersion();
    sps::runtime=version.string(".");
    sps::pluginVersion=std::format("{}.{}.{}",build.major(),build.minor(),build.patch());
    logs::info("SPS Controls {} on Skyrim {}",sps::pluginVersion,sps::runtime);
    if(!sps::supported(version)) {
        logs::warn("Unsupported Skyrim runtime {}; SPS Controls inactive",sps::runtime);
        return true;
    }
    auto* m=SKSE::GetMessagingInterface();
    return m && m->RegisterListener(sps::message);
}
