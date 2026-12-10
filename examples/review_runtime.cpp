/* Synthetic protocol example, NOT a game or gameplay qualification. */
#include "recomp_diagnostics/review_server.h"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <thread>
struct Example { bool quit=false,paused=true,prepared=false,scripted=false; uint64_t frame=0; };
int main() {
    Example e;
    RecompReviewConfig c{};
    c.engine="synthetic-review-example"; c.build_json="{\"purpose\":\"developer\"}";
    c.prepare="in_process";c.restart="reprepare";c.user=&e;
    c.status=[](void *u,RecompReviewStatus *s) {
        auto &v=*static_cast<Example *>(u);s->phase=v.paused?(v.prepared?"ready":"paused"):"running";
        s->scene=v.prepared?"restored":"none";s->scripted_input=v.scripted;
        s->paused=v.paused;s->frame=v.frame;
    };
    c.prepare_case=[](void *u,const char *,const char *,const char *args,char *error,size_t size) {
        char state[4096];if(recomp_review_json_string(args,"state",state,sizeof state)<0) {
            std::snprintf(error,size,"invalid state argument");return false;
        }
        uint64_t frame=0;if(recomp_review_json_uint64(args,"frame",&frame)<0) {
            std::snprintf(error,size,"invalid frame argument");return false;
        }
        auto &v=*static_cast<Example *>(u);v.frame=frame;v.prepared=true;v.paused=true;v.scripted=true;return true;
    };
    c.pause=[](void *u,char *,size_t) {static_cast<Example *>(u)->paused=true;return true;};
    c.resume=[](void *u,char *,size_t) {auto &v=*static_cast<Example *>(u);v.paused=false;v.scripted=false;return true;};
    c.capture_png=[](void *,const char *path,const char *,char *error,size_t size) {
        const unsigned char rgba[]={255,0,0,255}; // synthetic red pixel
        return recomp_review_write_png_rgba(path,1,1,rgba,4,error,size);
    };
    c.request_quit=[](void *u){static_cast<Example *>(u)->quit=true;};
    char error[1024];if(!recomp_review_prepare_from_env(&c,error,sizeof error)) {
        std::fprintf(stderr,"%s\n",error);return 1;
    }
    auto *server=recomp_review_create_from_env(&c,error,sizeof error);
    if(!server) {if(error[0])std::fprintf(stderr,"%s\n",error);return error[0]?1:0;}
    while(!e.quit) {recomp_review_poll(server);if(!e.paused)++e.frame;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    recomp_review_destroy(server);
}
