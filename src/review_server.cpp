/* Standard developer review facade over the existing bounded diagnostics
 * transport. This file is compiled only by the explicit review target. */
#ifndef RECOMP_DIAGNOSTICS_REVIEW_DEV
#error "Review listener must be compiled by the developer-only review target"
#endif
#include "recomp_diagnostics/review_server.h"
#include "diagnostics_server.h"
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <string>
#include <map>
#include <vector>
#include <memory>
#include <stdexcept>
#include <filesystem>
#include <fstream>
#include <cctype>
#include <charconv>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace {
/* A bounded, strict JSON reader for this facade, not an engine vocabulary DSL.
 * Keep byte ranges so arbitrary prepare args are passed through unchanged. */
struct Json {
    char kind = 0;
    size_t begin = 0, end = 0;
    std::string text;
    std::map<std::string, Json> members;
    std::vector<Json> items;
    const Json &get(const char *name) const {
        auto i = members.find(name);
        if (kind != '{' || i == members.end()) throw std::runtime_error(std::string("missing ") + name);
        return i->second;
    }
    std::string string() const {
        if (kind != 's' || text.find('\0') != std::string::npos)
            throw std::runtime_error("expected a string without NUL");
        return text;
    }
};
class Reader {
    const std::string &s;
    size_t p = 0, nodes = 0;
    [[noreturn]] void bad() { throw std::runtime_error("invalid or over-complex JSON request"); }
    void ws() { while (p < s.size() && (s[p]==' ' || s[p]=='\t' || s[p]=='\r' || s[p]=='\n')) ++p; }
    void take(char c) { if (p >= s.size() || s[p++] != c) bad(); }
    unsigned hex() {
        unsigned n=0;
        for (int i=0;i<4;++i) {
            if (p>=s.size()) bad();
            unsigned char c=s[p++]; unsigned v;
            if(c>='0'&&c<='9') v=c-'0'; else if(c>='a'&&c<='f') v=c-'a'+10;
            else if(c>='A'&&c<='F') v=c-'A'+10; else {bad();}
            n=n*16+v;
        }
        return n;
    }
    static void utf8(std::string &o,unsigned c) {
        if(c<0x80) o+=char(c);
        else if(c<0x800) {o+=char(0xc0|(c>>6));o+=char(0x80|(c&63));}
        else if(c<0x10000) {o+=char(0xe0|(c>>12));o+=char(0x80|((c>>6)&63));o+=char(0x80|(c&63));}
        else {o+=char(0xf0|(c>>18));o+=char(0x80|((c>>12)&63));o+=char(0x80|((c>>6)&63));o+=char(0x80|(c&63));}
    }
    std::string str() {
        take('"'); std::string out;
        while (p<s.size()) {
            unsigned char c=s[p++]; if(c=='"') return out;
            if(c<32) bad();
            if(c!='\\') {
                if(c<0x80) {out+=char(c);continue;}
                unsigned n=c>=0xc2&&c<=0xdf?1:c>=0xe0&&c<=0xef?2:c>=0xf0&&c<=0xf4?3:0;
                if(!n)bad();unsigned cp=c&((1u<<(6-n))-1);out+=char(c);
                for(unsigned i=0;i<n;++i) {if(p>=s.size())bad();unsigned char v=s[p++];
                    if((v&0xc0)!=0x80)bad();cp=(cp<<6)|(v&63);out+=char(v);}
                if(cp<(n==1?0x80u:n==2?0x800u:0x10000u)||cp>0x10ffffu||(cp>=0xd800&&cp<=0xdfff))bad();
                continue;
            }
            if(p>=s.size()) bad();
            switch(s[p++]) {
            case '"':out+='"';break;case '\\':out+='\\';break;case '/':out+='/';break;
            case 'b':out+='\b';break;case 'f':out+='\f';break;case 'n':out+='\n';break;
            case 'r':out+='\r';break;case 't':out+='\t';break;
            case 'u': { unsigned n=hex();
                if(n>=0xd800 && n<=0xdbff) {take('\\');take('u');unsigned low=hex();
                    if(low<0xdc00||low>0xdfff)bad();n=0x10000+((n-0xd800)<<10)+(low-0xdc00);}
                else if(n>=0xdc00&&n<=0xdfff)bad();
                utf8(out,n);break;}
            default:bad();
            }
        }
        bad();
    }
    Json value(unsigned depth) {
        if(depth>32 || ++nodes>16384) bad(); ws();
        if(p>=s.size())bad(); Json j; j.begin=p;char c=s[p];j.kind=c;
        if(c=='{') {
            ++p;ws(); if(p<s.size()&&s[p]=='}')++p;
            else while(true) {ws();std::string key=str();ws();take(':');
                Json v=value(depth+1);if(!j.members.emplace(key,std::move(v)).second)bad();
                ws();if(p<s.size()&&s[p]=='}'){++p;break;}take(',');}
        } else if(c=='[') {
            ++p;ws();if(p<s.size()&&s[p]==']')++p;
            else while(true) {j.items.push_back(value(depth+1));ws();
                if(p<s.size()&&s[p]==']'){++p;break;}take(',');}
        } else if(c=='"') {j.kind='s';j.text=str();}
        else if(c=='t'||c=='f'||c=='n') {
            const char *literal=c=='t'?"true":c=='f'?"false":"null";
            for(const char *q=literal;*q;++q)take(*q);
        } else {
            j.kind='N';if(c=='-')++p;
            if(p>=s.size())bad();
            if(s[p]=='0')++p;
            else {if(s[p]<'1'||s[p]>'9')bad();while(p<s.size()&&std::isdigit((unsigned char)s[p]))++p;}
            if(p<s.size()&&s[p]=='.') {++p;size_t first=p;while(p<s.size()&&std::isdigit((unsigned char)s[p]))++p;if(first==p)bad();}
            if(p<s.size()&&(s[p]=='e'||s[p]=='E')) {++p;if(p<s.size()&&(s[p]=='+'||s[p]=='-'))++p;
                size_t first=p;while(p<s.size()&&std::isdigit((unsigned char)s[p]))++p;if(first==p)bad();}
            j.text=s.substr(j.begin,p-j.begin);
        }
        j.end=p;return j;
    }
public:
    explicit Reader(const std::string &text):s(text){}
    Json parse() {if(s.size()>262144)bad();Json j=value(0);ws();if(p!=s.size())bad();return j;}
};
std::string quote(const std::string &s) {
    std::string out="\"";const char hex[]="0123456789abcdef";
    for(unsigned char c:s) {
        if(c=='"'||c=='\\') {out+='\\';out+=char(c);}
        else if(c<32) {out+="\\u00";out+=hex[c>>4];out+=hex[c&15];}
        else out+=char(c);
    }
    return out+'"';
}
void error_text(char *error,size_t size,const std::string &text) {
    if(error&&size) {std::snprintf(error,size,"%s",text.c_str());error[size-1]=0;}
}
unsigned long pid() {
#ifdef _WIN32
    return GetCurrentProcessId();
#else
    return static_cast<unsigned long>(getpid());
#endif
}
std::string environment(const char *name) {
#ifdef _WIN32
    std::wstring key;for(const char *c=name;*c;++c)key+=wchar_t(*c);
    const wchar_t *wide=_wgetenv(key.c_str());if(!wide)return {};
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide,-1,nullptr,0,nullptr,nullptr);
    if(n<=0)throw std::runtime_error("invalid Unicode review environment");
    std::string out(n,0);WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide,-1,&out[0],n,nullptr,nullptr);out.pop_back();return out;
#else
    const char *v=std::getenv(name);return v?v:"";
#endif
}
bool one_of(const char *value,std::initializer_list<const char *> choices) {
    if(!value)return false;for(auto c:choices)if(!std::strcmp(value,c))return true;return false;
}
}

struct RecompReviewServer {
    RecompReviewConfig c{};
    DiagServer *transport=nullptr;
    std::string session, build, views;
    bool quitting=false;
    ~RecompReviewServer() {diag_server_destroy(transport);}
    static void after_quit(void *user) {
        auto *self=static_cast<RecompReviewServer *>(user);
        self->c.request_quit(self->c.user);
    }
    static void malformed(void *,DiagServer *server,const char *) {
        diag_server_reply(server,"{\"id\":null,\"ok\":false,\"error\":\"invalid request framing\"}");
    }
    static void dispatch(void *user,DiagServer *server,const char *line) {
        auto *self=static_cast<RecompReviewServer *>(user);
        std::string id="null";
        try {
            std::string raw(line);Json request=Reader(raw).parse();
            const Json &rid=request.get("id");
            if(rid.kind!='N'||rid.text.find_first_not_of("-0123456789")!=std::string::npos)
                throw std::runtime_error("id must be an integer");
            id=rid.text;
            std::string cmd=request.get("cmd").string();
            const Json &args=request.get("args");if(args.kind!='{')throw std::runtime_error("args must be an object");
            if(self->quitting)throw std::runtime_error("runtime is closing");
            std::string fields;char error[1024]={};bool ok=true;
            auto &c=self->c;
            if(cmd=="hello") {
                fields=",\"protocol\":1,\"engine\":"+quote(c.engine)+",\"build\":"+self->build+
                    ",\"pid\":"+std::to_string(pid())+",\"session\":"+quote(self->session)+
                    ",\"capabilities\":{\"run_control\":"+(c.pause&&c.resume?"true":"false")+
                    ",\"capture\":"+(c.capture_png?"true":"false")+",\"prepare\":"+quote(c.prepare)+
                    ",\"restart\":"+quote(c.restart)+",\"capture_views\":"+self->views+"}";
            } else if(cmd=="status") {
                RecompReviewStatus st{"starting","none",false,true,0};c.status(c.user,&st);
                if(!one_of(st.phase,{"launcher","starting","preparing","ready","running","paused","exited"}) ||
                   !one_of(st.scene,{"none","pending","restored","cold_start","failed","route_done"}))
                    throw std::runtime_error("engine returned an invalid review status");
                fields=",\"phase\":"+quote(st.phase)+",\"scene\":"+quote(st.scene)+
                    ",\"input\":"+quote(st.scripted_input?"scripted":"live")+",\"frame\":"+std::to_string(st.frame)+
                    ",\"paused\":"+(st.paused?"true":"false");
            } else if(cmd=="prepare") {
                if(!c.prepare_case||std::strcmp(c.prepare,"in_process"))throw std::runtime_error("in-process prepare unavailable");
                auto name=args.get("case").string();auto mode_it=args.members.find("mode");std::string mode;
                if(mode_it!=args.members.end()&&mode_it->second.kind!='n')mode=mode_it->second.string();
                const Json &setup=args.get("args");if(setup.kind!='{')throw std::runtime_error("prepare args must be an object");
                auto setup_raw=raw.substr(setup.begin,setup.end-setup.begin);
                ok=c.prepare_case(c.user,name.c_str(),mode.c_str(),setup_raw.c_str(),error,sizeof error);
            } else if(cmd=="pause"||cmd=="resume") {
                auto callback=cmd=="pause"?c.pause:c.resume;
                if(!c.pause||!c.resume)throw std::runtime_error("run control unavailable");
                ok=callback(c.user,error,sizeof error);
            } else if(cmd=="capture") {
                if(!c.capture_png)throw std::runtime_error("capture unavailable");
                auto path=args.get("path").string();std::string view="presented";
                auto v=args.members.find("view");if(v!=args.members.end())view=v->second.string();
                bool allowed=false;for(auto &item:Reader(self->views).parse().items)if(item.string()==view)allowed=true;
                if(!allowed)throw std::runtime_error("capture view unavailable");
                ok=c.capture_png(c.user,path.c_str(),view.c_str(),error,sizeof error);
                if(ok)fields=",\"path\":"+quote(path)+",\"captures\":{"+quote(view)+":"+quote(path)+"}";
            } else if(cmd=="quit") {
                if(!c.request_quit)throw std::runtime_error("graceful quit unavailable");
                std::string reply="{\"id\":"+id+",\"ok\":true}";
                if(!diag_server_reply(server,reply.c_str()) || !diag_server_after_reply(server,after_quit,self))
                    throw std::runtime_error("could not queue quit reply");
                self->quitting=true;return;
            } else throw std::runtime_error("unsupported review command");
            error[sizeof error-1]=0;
            std::string reply="{\"id\":"+id+",\"ok\":"+(ok?"true":"false")+
                (ok?fields:",\"error\":"+quote(error[0]?error:"engine refused command"))+"}";
            diag_server_reply(server,reply.c_str());
        } catch(const std::exception &e) {
            auto reply="{\"id\":"+id+",\"ok\":false,\"error\":"+quote(e.what())+"}";
            diag_server_reply(server,reply.c_str());
        } catch(...) {malformed(nullptr,server,nullptr);}
    }
};

extern "C" RecompReviewServer *recomp_review_create_from_env(const RecompReviewConfig *config,char *error,size_t size) {
    error_text(error,size,"");
    try {
        auto endpoint=environment("RECOMP_REVIEW_ENDPOINT_FILE");if(endpoint.empty())return nullptr;
        if(!config||!config->engine||!config->status||!config->request_quit ||
           !one_of(config->prepare,{"in_process","at_launch","none"})||
           (!std::strcmp(config->prepare,"in_process")&&!config->prepare_case)||
           !one_of(config->restart,{"reprepare","relaunch","relaunch_owner_play"}) ||
           (!std::strcmp(config->restart,"reprepare")&&(!config->prepare_case||std::strcmp(config->prepare,"in_process"))))
            throw std::runtime_error("invalid developer review configuration");
        auto self=std::make_unique<RecompReviewServer>();self->c=*config;
        self->session=environment("RECOMP_REVIEW_SESSION");
        if(self->session.empty())throw std::runtime_error("review session identity is missing");
        self->build=config->build_json?config->build_json:"{}";
        auto build=Reader(self->build).parse();
        if(build.kind!='{')throw std::runtime_error("build identity must be an object");
        for(auto &item:build.members)item.second.string();
        self->views=config->capture_views_json?config->capture_views_json:"[\"presented\"]";
        auto views=Reader(self->views).parse();if(views.kind!='['||views.items.empty())throw std::runtime_error("capture views must be an array");
        bool presented=false;for(auto &v:views.items)if(v.string()=="presented")presented=true;
        if(config->capture_png&&!presented)throw std::runtime_error("capture views must include presented composition");
        self->transport=diag_server_create(0);if(!self->transport)throw std::runtime_error("review bind failed");
        if(!diag_server_protocol(self->transport,262144,1048576,RecompReviewServer::malformed,self.get()) ||
           !diag_server_raw_handler(self->transport,RecompReviewServer::dispatch,self.get()))
            throw std::runtime_error("review transport configuration failed");
        auto target=std::filesystem::u8path(endpoint);auto temporary=target;
        temporary+=".tmp-"+std::to_string(pid());
        std::string record="{\"protocol\":1,\"pid\":"+std::to_string(pid())+",\"port\":"+
            std::to_string(diag_server_port(self->transport))+",\"session\":"+quote(self->session)+
            ",\"engine\":"+quote(config->engine)+"}\n";
        {std::ofstream out(temporary,std::ios::binary|std::ios::trunc);out<<record;out.close();
            if(!out)throw std::runtime_error("cannot publish review endpoint file");}
#ifdef _WIN32
        if(!MoveFileExW(temporary.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("cannot atomically replace review endpoint file");
#else
        std::filesystem::rename(temporary,target);
#endif
        return self.release();
    } catch(const std::exception &e) {error_text(error,size,e.what());return nullptr;}
      catch(...) {error_text(error,size,"review initialization failed");return nullptr;}
}
extern "C" void recomp_review_poll(RecompReviewServer *self) {if(self)diag_server_poll(self->transport);}
extern "C" void recomp_review_destroy(RecompReviewServer *self) {delete self;}
extern "C" int recomp_review_json_string(const char *json,const char *key,char *out,size_t size) {
    if(!json||!key||!out||!size)return -1;
    out[0]=0;
    try {
        std::string raw(json);auto args=Reader(raw).parse();if(args.kind!='{')return -1;
        auto item=args.members.find(key);if(item==args.members.end())return 0;
        auto value=item->second.string();if(value.size()>=size)return -1;
        std::memcpy(out,value.c_str(),value.size()+1);return 1;
    } catch(...) {return -1;}
}
extern "C" int recomp_review_json_uint64(const char *json,const char *key,uint64_t *out) {
    if(!json||!key||!out)return -1;
    try {
        std::string raw(json);auto args=Reader(raw).parse();if(args.kind!='{')return -1;
        auto item=args.members.find(key);if(item==args.members.end())return 0;
        const auto &value=item->second;
        if(value.kind!='N'||value.text.find_first_not_of("0123456789")!=std::string::npos)return -1;
        uint64_t number;auto end=value.text.data()+value.text.size();
        auto result=std::from_chars(value.text.data(),end,number);
        if(result.ec!=std::errc{}||result.ptr!=end)return -1;
        *out=number;return 1;
    } catch(...) {return -1;}
}
extern "C" int recomp_review_environment(const char *name,char *out,size_t size) {
    if(!out||!size)return -1;
    out[0]=0;
    try {
        if(!name||std::strncmp(name,"RECOMP_REVIEW_",14))return -1;
        auto value=environment(name);
        if(value.size()>=size)return -1;
        std::memcpy(out,value.c_str(),value.size()+1);
        return value.empty()?0:1;
    }catch(...){return -1;}
}
extern "C" bool recomp_review_prepare_from_env(const RecompReviewConfig *c,char *error,size_t size) {
    error_text(error,size,"");
    try {
        if(environment("RECOMP_REVIEW_ENDPOINT_FILE").empty())return true;
        auto raw=environment("RECOMP_REVIEW_CASE");if(raw.empty())return true;
        if(!c||!c->prepare_case)throw std::runtime_error("launch preparation callback is missing");
        auto request=Reader(raw).parse();auto name=request.get("case").string();
        std::string mode;auto item=request.members.find("mode");
        if(item!=request.members.end()&&item->second.kind!='n')mode=item->second.string();
        const auto &args=request.get("args");if(args.kind!='{')throw std::runtime_error("launch args must be an object");
        auto setup=raw.substr(args.begin,args.end-args.begin);
        bool ok=c->prepare_case(c->user,name.c_str(),mode.c_str(),setup.c_str(),error,size);
        if(error&&size)error[size-1]=0;
        if(!ok&&(!error||!size||!error[0]))error_text(error,size,"engine refused launch preparation");
        return ok;
    } catch(const std::exception &e) {error_text(error,size,e.what());return false;}
      catch(...) {error_text(error,size,"launch preparation failed");return false;}
}
