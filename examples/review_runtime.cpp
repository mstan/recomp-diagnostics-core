/* Synthetic protocol example, NOT a game or gameplay qualification. */
#include "recomp_diagnostics/review_server.h"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <thread>
struct Example { bool quit=false,paused=true,prepared=false; uint64_t frame=0; };
int main() {
    Example e;
    RecompReviewConfig c{};
    c.engine="synthetic-review-example"; c.build_json="{\"purpose\":\"developer\"}";
    c.prepare="in_process";c.restart="reprepare";c.user=&e;
    c.status=[](void *u,RecompReviewStatus *s) {
        auto &v=*static_cast<Example *>(u);s->phase=v.paused?(v.prepared?"ready":"paused"):"running";
        s->scene=v.prepared?"restored":"none";s->scripted_input=v.prepared&&v.paused;
        s->paused=v.paused;s->frame=v.frame;
    };
    c.prepare_case=[](void *u,const char *,const char *,const char *,char *,size_t) {
        auto &v=*static_cast<Example *>(u);v.prepared=true;v.paused=true;return true;
    };
    c.pause=[](void *u,char *,size_t) {static_cast<Example *>(u)->paused=true;return true;};
    c.resume=[](void *u,char *,size_t) {static_cast<Example *>(u)->paused=false;return true;};
    c.capture_png=[](void *,const char *path,const char *,char *error,size_t size) {
        // One synthetic red pixel, not captured game content.
        const unsigned char png[]={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,1,0,0,0,1,
            8,2,0,0,0,144,119,83,222,0,0,0,12,73,68,65,84,8,215,99,248,207,192,0,0,3,1,1,0,24,
            221,141,176,0,0,0,0,73,69,78,68,174,66,96,130};
        std::ofstream out(path,std::ios::binary);out.write(reinterpret_cast<const char *>(png),sizeof png);
        if(!out) {std::snprintf(error,size,"capture file unavailable");return false;}return true;
    };
    c.request_quit=[](void *u){static_cast<Example *>(u)->quit=true;};
    char error[1024];auto *server=recomp_review_create_from_env(&c,error,sizeof error);
    if(!server) {if(error[0])std::fprintf(stderr,"%s\n",error);return error[0]?1:0;}
    while(!e.quit) {recomp_review_poll(server);if(!e.paused)++e.frame;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    recomp_review_destroy(server);
}
