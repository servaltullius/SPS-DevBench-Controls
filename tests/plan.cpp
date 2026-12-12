#include "Plan.h"
#include <iostream>
using namespace sps;
int main() try {
    int checks=0;
    auto test=[&](bool ok){ if(!ok) throw std::runtime_error("check "+std::to_string(checks+1)); ++checks; };
    auto plan=[](const char* s){return compile(Json::parse(s),3840,2160);};
    auto fail=[&](const char* s){
        bool failed=false;
        try{ plan(s); } catch(const std::exception&) { failed=true; }
        if(!failed) std::cerr<<"unexpected pass: "<<s<<'\n';
        test(failed);
    };
    for(int dx : {-15888,-23,-1,0,1,777,16000}) for(int dy:{-333,1,300})
        for(int ms : {0,16,39,120,2000,9999}) {
            auto p=compile({{"action","look"},{"dx",dx},{"dy",dy},{"durationMs",ms}},3840,2160);
            int x=0,y=0;
            for(auto& s:p.steps) {x+=s.x; y+=s.y;}
            test(x==dx && y==dy && p.duration==ms);
        }
    auto scroll=plan(R"({"action":"wheel","steps":-4,"intervalMs":50})");
    test(scroll.steps.size()==4 && scroll.steps[3].x==9 && scroll.duration==150);
    test(plan(R"({"action":"wheel","steps":1})").steps[0].x==8);
    auto drag=plan(R"({"action":"drag","x":12,"y":34,"toX":0,"toY":2159,"button":"right"})");
    test(drag.steps[1].x==257 && drag.steps.back().op==Op::up && drag.steps[drag.steps.size()-2].y==2159);
    auto chord=plan(R"({"action":"chord","keys":["shift","w","mouse8"]})");
    test(chord.steps[0].x==42 && chord.steps[2].x==263 && chord.steps[4].x==263 && chord.steps.back().x==42);
    test(plan(R"({"action":"click","button":"middle"})").steps[0].x==258);
    test(plan(R"({"action":"tap","key":"tab"})").steps[0].x==15);
    test(plan(R"({"action":"sequence","events":[{"action":"down","key":"w"},{"action":"look","dx":6},{"action":"wheel","steps":2},{"action":"up","key":"w"}]})").steps.size()==5);
    test(plan(R"({"action":"releaseAll"})").steps[0].op==Op::release);
    for(const auto [width,height] : {std::pair{1280,720},std::pair{1920,1080},std::pair{3440,1440},std::pair{2160,3840}}) {
        Json req={{"action","move"},{"x",width-1},{"y",height-1}};
        auto edge=compile(req,width,height);
        test(edge.steps.size()==1 && edge.steps.front().x==width-1 && edge.steps.front().y==height-1);
        bool rejected=false;
        try { compile(req,width-1,height); }
        catch(const std::invalid_argument&) { rejected=true; }
        test(rejected);
        rejected=false;
        try { compile(req,width,height-1); }
        catch(const std::invalid_argument&) { rejected=true; }
        test(rejected);
    }
    fail(R"({"action":"wheel","steps":0})");
    fail(R"({"action":"wheel","steps":-65})");
    fail(R"({"action":"wheel","steps":1.5})");
    fail(R"({"action":"wheel","steps":18446744073709551615})");
    fail(R"({"action":"look","dx":0})");
    fail(R"({"action":"look","dy":16001})");
    fail(R"({"action":"move","x":3840,"y":800})");
    fail(R"({"action":"move","x":-1,"y":800})");
    fail(R"({"action":"click","button":"w"})");
    fail(R"({"action":"click","buttons":"right"})");
    fail(R"({"action":"click","toX":30,"toY":38})");
    fail(R"({"action":"drag","x":2,"y":2,"toX":2})");
    fail(R"({"action":"down","key":264})");
    fail(R"({"action":"down","key":"mouse9"})");
    fail(R"({"action":"down","key":"w","maxHoldMs":20001})");
    fail(R"({"action":"up","key":"w"})");
    fail(R"({"action":"chord","keys":["shift","leftShift"]})");
    fail(R"({"action":"sequence","events":[{"action":"down","key":"w"}]})");
    fail(R"({"action":"sequence","events":[{"action":"sequence","events":[]}]})");
    fail(R"({"action":"sequence","events":[{"action":"wait","durationMs":10000},{"action":"wait","durationMs":3000}]})");
    fail(R"({"action":"sequence","events":[{"action":"wheel","steps":64,"intervalMs":0},{"action":"wheel","steps":64,"intervalMs":0},{"action":"wheel","steps":64,"intervalMs":0},{"action":"wheel","steps":64,"intervalMs":0},{"action":"wheel","steps":1}]})");
    std::cout<<checks<<" checks passed\n";
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
