// SPDX-License-Identifier: GPL-3.0
#pragma once
#include "KeyboardInputState.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace sps {
using Json = nlohmann::json;
enum class Op { down, up, wheel, move, look, wait, release };
struct Step {
    Op op;
    int x = 0, y = 0, delay = 0;
};
struct Plan {
    std::vector<Step> steps;
    int duration = 0;
    std::string owner;
    void add(Op op, int x=0, int y=0, int delay=0) {
        duration += delay;
        if (duration > 12000 || steps.size() >= 256)
            throw std::invalid_argument("limit 12 seconds / 256 polls per command");
        steps.push_back({op,x,y,delay});
    }
};
inline void require(bool test, const char* message) {
    if (!test) throw std::invalid_argument(message);
}
inline int number(const Json& arg, const char* name, int lo, int hi, int fallback=-100000) {
    if (!arg.contains(name) && fallback != -100000) return fallback;
    if (arg.contains(name)) {
        const auto& v = arg.at(name);
        if (v.is_number_integer()) {
            auto n=v.get<double>();
            if (n>=lo && n<=hi) return v.get<int>();
        }
    }
    throw std::invalid_argument(std::string(name)+" must be an integer in "+std::to_string(lo)+".."+std::to_string(hi));
}
inline int keyCode(const Json& v) {
    if (v.is_number_integer() && v >= 1 && v <= 263) return v.get<int>();
    if (v.is_string()) {
        auto s=v.get<std::string>();
        if (s.size()==6 && s.starts_with("mouse") && s[5]>='4' && s[5]<='8') return 255+s[5]-'0';
        if (auto k=dvb::ResolveKeyboardKey(s)) return k->scancode;
    }
    throw std::invalid_argument("expected DIK key name or code 1..255, mouse1..mouse8 or 256..263");
}
inline int button(const Json& a) {
    if (a.contains("key")) {
        require(!a.contains("button"),"use key or button");
        return keyCode(a.at("key"));
    }
    auto b=a.at("button");
    if (b=="left") return 256;
    if (b=="right") return 257;
    if (b=="middle") return 258;
    int k=keyCode(b);
    require(k>=256,"expected mouse button");
    return k;
}
inline void validateFields(const Json& a, bool nested) {
    const std::string act=a.at("action");
    static const std::map<std::string,std::set<std::string>> allowed{
        {"down",{"key","button","maxHoldMs"}},{"up",{"key","button"}},
        {"click",{"key","button","x","y","durationMs"}},
        {"drag",{"key","button","x","y","toX","toY","durationMs"}},
        {"move",{"x","y"}},{"look",{"dx","dy","durationMs"}},
        {"wheel",{"steps","intervalMs"}},{"tap",{"key","button","durationMs"}},
        {"chord",{"keys","durationMs"}},{"wait",{"durationMs"}},
        {"sequence",{"events"}},{"releaseAll",{}}
    };
    const auto it=allowed.find(act);
    require(it!=allowed.end(),"unknown action");
    for(auto& [k,v]:a.items()) {
        if(k=="action" || (!nested && k=="owner")) continue;
        if(!it->second.contains(k) || (nested && k=="maxHoldMs"))
            throw std::invalid_argument("unexpected field "+k+" for "+act);
    }
}
inline Plan compile(const Json& args, int width, int height, std::set<int> held={}) {
    Plan p;
    validateFields(args,false);
    p.owner=args.value("owner","sps");
    require(!p.owner.empty() && p.owner.size()<=64, "invalid owner");
    const std::string root=args.at("action");
    if (root=="releaseAll") { p.add(Op::release); return p; }
    const bool sequence=root=="sequence";
    const Json list=sequence ? args.at("events") : Json::array({args});
    require(list.is_array() && list.size()>=1 && list.size()<=64, "expected 1..64 events");
    auto initial=held;
    for(const auto& a : list) {
        if(sequence) validateFields(a,true);
        const std::string act=a.at("action");
        auto duration=[&](int def){return number(a,"durationMs",0,10000,def);};
        auto down=[&](int k,int maxMs=20000){
            require(held.size()<6 && held.insert(k).second,"already down or more than six holds");
            p.add(Op::down,k,maxMs);
        };
        auto up=[&](int k){
            require(held.erase(k)!=0, "button is not held");
            p.add(Op::up,k);
        };
        auto point=[&](const char* x, const char* y){
            return std::pair{number(a,x,0,width-1),number(a,y,0,height-1)};
        };
        auto path=[&](Op op,int x,int y,int tx,int ty){
            const int ms=duration(op==Op::move ? 240 : 0);
            const int n=std::clamp((ms+15)/16,1,120);
            int px=x,py=y;
            for(int i=1;i<=n;++i) {
                const int nx=x+int(std::lround(double(tx-x)*i/n));
                const int ny=y+int(std::lround(double(ty-y)*i/n));
                int dt=ms*i/n-ms*(i-1)/n;
                if(op==Op::move) p.add(op,nx,ny,dt);
                else if(nx==px && ny==py) p.add(Op::wait,0,0,dt);
                else p.add(op,nx-px,ny-py,dt);
                px=nx; py=ny;
            }
        };
        if(act=="move" || act=="click" || act=="drag") {
            if(act!="click" || a.contains("x") || a.contains("y")) {
                auto [x,y]=point("x","y");
                p.add(Op::move,x,y,act=="move" ? 0 : 45);
            }
            if(act!="move") {
                int k=(a.contains("button")||a.contains("key")) ? button(a) : 256;
                require(k>=256,"click and drag require a mouse button");
                down(k);
                if(act=="drag") {
                    auto [x,y]=point("x","y"); auto [tx,ty]=point("toX","toY");
                    path(Op::move,x,y,tx,ty);
                } else p.add(Op::wait,0,0,duration(50));
                up(k);
            }
        } else if(act=="look") {
            int dx=number(a,"dx",-16000,16000,0),dy=number(a,"dy",-16000,16000,0);
            require(dx || dy,"look needs nonzero dx or dy");
            path(Op::look,0,0,dx,dy);
        } else if(act=="wheel") {
            int count=number(a,"steps",-64,64);
            require(count!=0,"wheel steps cannot be zero");
            int interval=number(a,"intervalMs",0,1000,85);
            for(int i=1;i<=std::abs(count);++i)
                p.add(Op::wheel,count>0 ? 8 : 9,0,i==std::abs(count) ? 0 : interval);
        } else if(act=="down") {
            down(button(a),sequence ? 20000 : number(a,"maxHoldMs",100,15000,5000));
        } else if(act=="up") {
            up(button(a));
        } else if(act=="tap" || act=="chord") {
            std::vector<int> keys;
            if(act=="chord") {
                auto& arr=a.at("keys");
                require(arr.is_array() && !arr.empty() && arr.size()<=6, "expected 1..6 keys");
                for(const auto& key:arr) keys.push_back(keyCode(key));
            } else keys.push_back(button(a));
            for(int k:keys) down(k);
            p.add(Op::wait,0,0,duration(50));
            for(auto it=keys.rbegin();it!=keys.rend();++it) up(*it);
        } else if(act=="wait") {
            p.add(Op::wait,0,0,number(a,"durationMs",1,10000));
        } else throw std::invalid_argument("unknown or nested action");
    }
    require(!sequence || held==initial,"balance down/up within a sequence");
    return p;
}
}
