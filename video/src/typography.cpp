#include "typography.hpp"
#include <harfbuzz/src/hb-ot.h>
extern "C" {
#include <SheenBidi.h>
}
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <cstdio>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <dwrite.h>
#elif defined(__APPLE__)
#include <CoreText/CoreText.h>
#endif

namespace typography {
namespace fs=std::filesystem;
using namespace scv;
template<class T,void (*Release)(T*)>
using Handle=std::unique_ptr<T,decltype(Release)>;
using Blob=Handle<hb_blob_t,hb_blob_destroy>;
using Font=Handle<hb_font_t,hb_font_destroy>;

static Blob load(const std::string& path) {
    std::ifstream file(fs::u8path(path),std::ios::binary|std::ios::ate);
    auto n=file.tellg();
    if (n<=0 || n>128*1024*1024) return {nullptr,hb_blob_destroy};
    auto bytes=std::make_unique<char[]>(size_t(n));
    if (!file.seekg(0).read(bytes.get(),n)) return {nullptr,hb_blob_destroy};
    char* ptr=bytes.release();
    return {hb_blob_create(ptr,unsigned(n),HB_MEMORY_MODE_READONLY,ptr,
        [](void* p){delete[] static_cast<char*>(p);}),hb_blob_destroy};
}

std::vector<Face> inspect(const std::string& path,const std::string& origin) {
    auto blob=load(path);
    std::vector<Face> out;
    if (!blob) return out;
    unsigned length=0;
    auto bytes=hb_blob_get_data(blob.get(),&length);
    uint64_t hash=14695981039346656037ULL;
    for (unsigned i=0;i<length;++i) hash=(hash^uint8_t(bytes[i]))*1099511628211ULL;
    for (unsigned i=0;i<std::min(256u,hb_face_count(blob.get()));++i) {
        Handle<hb_face_t,hb_face_destroy> face(hb_face_create(blob.get(),i),hb_face_destroy);
        auto f=face.get();
        if (!hb_face_get_glyph_count(f)) continue;
        auto name=[&](hb_ot_name_id_t k){
            char s[256]={};
            unsigned n=sizeof(s);
            hb_ot_name_get_utf8(f,k,HB_LANGUAGE_INVALID,&n,s);
            return std::string(s,n);
        };
        auto title=name(HB_OT_NAME_ID_FULL_NAME);
        if (title.empty()) title=fs::u8path(path).stem().u8string();
        Face entry{path,std::to_string(hash)+"-"+std::to_string(i),title,origin,i,{}};
        hb_ot_var_axis_info_t info[64];
        unsigned n=64;
        hb_ot_var_get_axis_infos(f,0,&n,info);
        for (unsigned k=0;k<n;++k) {
            char tag[4];
            hb_tag_to_string(info[k].tag,tag);
            entry.axes.push_back({std::string(tag,4),info[k].min_value,info[k].default_value,info[k].max_value});
        }
        if (!entry.axes.empty()) {
            auto family=name(HB_OT_NAME_ID_TYPOGRAPHIC_FAMILY);
            if (!family.empty()) entry.name=family;
        }
        out.push_back(std::move(entry));
    }
    return out;
}

static std::set<std::string> installed() {
    std::set<std::string> paths;
#ifdef _WIN32
    IDWriteFactory* factory=nullptr;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(&factory)))) return paths;
    IDWriteFontCollection* fonts=nullptr;
    if (SUCCEEDED(factory->GetSystemFontCollection(&fonts,TRUE))) {
        for (UINT32 i=0;i<fonts->GetFontFamilyCount();++i) {
            IDWriteFontFamily* family=nullptr;
            if (FAILED(fonts->GetFontFamily(i,&family))) continue;
            for (UINT32 j=0;j<family->GetFontCount();++j) {
                IDWriteFont* font=nullptr;
                if (FAILED(family->GetFont(j,&font))) continue;
                IDWriteFontFace* face=nullptr;
                if (SUCCEEDED(font->CreateFontFace(&face))) {
                    UINT32 count=1;
                    IDWriteFontFile* file=nullptr;
                    if (SUCCEEDED(face->GetFiles(&count,&file)) && count==1) {
                        IDWriteFontFileLoader* loader=nullptr;
                        if (SUCCEEDED(file->GetLoader(&loader))) {
                            IDWriteLocalFontFileLoader* local=nullptr;
                            if (SUCCEEDED(loader->QueryInterface(IID_PPV_ARGS(&local)))) {
                                const void* key=nullptr;
                                UINT32 len=0,n=0;
                                if (SUCCEEDED(file->GetReferenceKey(&key,&len)) &&
                                    SUCCEEDED(local->GetFilePathLengthFromKey(key,len,&n))) {
                                    std::vector<wchar_t> text(n+1);
                                    if (SUCCEEDED(local->GetFilePathFromKey(key,len,text.data(),n+1)))
                                        paths.insert(fs::path(text.data()).u8string());
                                }
                                local->Release();
                            }
                            loader->Release();
                        }
                        file->Release();
                    }
                    face->Release();
                }
                font->Release();
            }
            family->Release();
        }
        fonts->Release();
    }
    factory->Release();
#elif defined(__APPLE__)
    auto urls=CTFontManagerCopyAvailableFontURLs();
    if (urls) {
        for (CFIndex i=0;i<CFArrayGetCount(urls);++i) {
            UInt8 path[4096];
            if (CFURLGetFileSystemRepresentation(static_cast<CFURLRef>(CFArrayGetValueAtIndex(urls,i)),true,path,sizeof(path)))
                paths.insert(reinterpret_cast<char*>(path));
        }
        CFRelease(urls);
    }
#else
    if (auto pipe=popen("fc-list -f '%{file}\\n'","r")) {
        char path[4096];
        while (fgets(path,sizeof(path),pipe)) {
            std::string s(path);
            if (!s.empty() && s.back()=='\n') s.pop_back();
            paths.insert(s);
        }
        pclose(pipe);
    }
#endif
    return paths;
}

std::vector<Face> discover(const std::string& project,const std::vector<std::string>& local) {
    std::vector<Face> out;
    std::set<std::string> ids;
    auto append=[&](std::string path,const char* origin) {
        auto ext=fs::u8path(path).extension().u8string();
        for (auto& c:ext) c=std::tolower((unsigned char)c);
        if (ext!=".otf" && ext!=".ttf" && ext!=".ttc" && ext!=".otc") return;
        for (auto face:inspect(path,origin))
            if (ids.insert(face.id).second) out.push_back(std::move(face));
    };
    if (!project.empty()) {
        std::error_code ec;
        for (fs::directory_iterator it(fs::u8path(project)/"Fonts",ec),end;!ec && it!=end;it.increment(ec))
            if (it->is_regular_file(ec)) append(it->path().u8string(),"Project");
    }
    for (auto& path:local) append(path,"Local");
    for (auto& path:installed()) append(path,"System");
    std::stable_sort(out.begin(),out.end(),[](auto& a,auto& b){return a.name<b.name;});
    return out;
}

struct Outline {
    Geometry geometry;
    double unit;
    Vec p(float x,float y) { return {x*unit,y*unit}; }
    void add(Segment s) { if (!geometry.paths.empty()) geometry.paths.back().segments.push_back(s); }
    static hb_draw_funcs_t* callbacks() {
        static Handle<hb_draw_funcs_t,hb_draw_funcs_destroy> funcs([]{
            auto f=hb_draw_funcs_create();
            using D=hb_draw_funcs_t;
            using S=hb_draw_state_t;
            using T=Segment::Type;
            hb_draw_funcs_set_move_to_func(f,[](D*,void* data,S*,float x,float y,void*){
                auto& o=*static_cast<Outline*>(data);
                o.geometry.paths.push_back({o.p(x,y),{},true});
            },nullptr,nullptr);
            hb_draw_funcs_set_line_to_func(f,[](D*,void* data,S*,float x,float y,void*){
                auto& o=*static_cast<Outline*>(data);
                o.add({T::Line,o.p(x,y)});
            },nullptr,nullptr);
            hb_draw_funcs_set_quadratic_to_func(f,[](D*,void* data,S*,float a,float b,float x,float y,void*){
                auto& o=*static_cast<Outline*>(data);
                o.add({T::Quadratic,o.p(x,y),o.p(a,b)});
            },nullptr,nullptr);
            hb_draw_funcs_set_cubic_to_func(f,[](D*,void* data,S*,float a,float b,float c,float d,float x,float y,void*){
                auto& o=*static_cast<Outline*>(data);
                o.add({T::Cubic,o.p(x,y),o.p(a,b),o.p(c,d)});
            },nullptr,nullptr);
            hb_draw_funcs_make_immutable(f);
            return f;
        }(),hb_draw_funcs_destroy);
        return funcs.get();
    }
};

struct Glyph { unsigned id; Vec offset; };
struct Cluster {
    unsigned byte=0;
    int line=0,word=0,number=0,inWord=0,inLine=0;
    bool space=false;
    double advance=0;
    std::vector<Glyph> glyphs;
};

struct Layout::Data {
    Font font{nullptr,hb_font_destroy};
    std::string id,text;
    double unit=1;
    std::map<std::string,float> variation;
    std::map<unsigned,Geometry> outlines;
    std::vector<Cluster> clusters;
    std::vector<int> words,lines;
    int characters=0;
    bool missing=false;

    explicit Data(const Face& face) : id(face.id) {
        auto blob=load(face.path);
        if (!blob) throw std::runtime_error("Unreadable font");
        auto f=hb_face_create(blob.get(),face.index);
        font.reset(hb_font_create(f));
        unit=1./hb_face_get_upem(f);
        hb_face_destroy(f);
        hb_ot_font_set_funcs(font.get());
    }

    void shape(const std::string& str) {
        clusters.clear();
        words.clear();
        lines.clear();
        characters=0;
        missing=false;
        for (size_t start=0;start<=str.size();) {
            size_t end=str.find('\n',start);
            if (end==std::string::npos) end=str.size();
            int line=int(lines.size());
            lines.push_back(0);
            std::map<unsigned,std::vector<size_t>> logical;
            SBCodepointSequence seq{SBStringEncodingUTF8,const_cast<char*>(str.data()+start),end-start};
            auto algo=seq.stringLength ? SBAlgorithmCreate(&seq) : nullptr;
            for (size_t pos=0;algo && pos<seq.stringLength;) {
                auto para=SBAlgorithmCreateParagraph(algo,pos,seq.stringLength-pos,SBLevelDefaultLTR);
                if (!para) break;
                auto len=SBParagraphGetLength(para);
                auto visual=len ? SBParagraphCreateLine(para,pos,len) : nullptr;
                if (visual) {
                    for (size_t r=0;r<SBLineGetRunCount(visual);++r) {
                        auto run=SBLineGetRunsPtr(visual)[r];
                        struct Span { size_t begin,end; hb_script_t script; };
                        std::vector<Span> spans;
                        for (SBUInteger k=run.offset;k<run.offset+run.length;) {
                            auto from=k;
                            auto cp=SBCodepointSequenceGetCodepointAt(&seq,&k);
                            auto script=hb_unicode_script(hb_unicode_funcs_get_default(),cp);
                            if (script==HB_SCRIPT_COMMON || script==HB_SCRIPT_INHERITED)
                                script=spans.empty()?HB_SCRIPT_UNKNOWN:spans.back().script;
                            if (!spans.empty() && spans.back().script==HB_SCRIPT_UNKNOWN) spans.back().script=script;
                            if (spans.empty() || script!=spans.back().script) spans.push_back({from,k,script});
                            else spans.back().end=k;
                        }
                        if (run.level&1) std::reverse(spans.begin(),spans.end());
                        for (auto span:spans) {
                            auto buf=hb_buffer_create();
                            hb_buffer_add_utf8(buf,str.data(),int(str.size()),unsigned(start+span.begin),int(span.end-span.begin));
                            hb_buffer_set_direction(buf,(run.level&1)?HB_DIRECTION_RTL:HB_DIRECTION_LTR);
                            hb_buffer_set_script(buf,span.script);
                            hb_buffer_set_language(buf,hb_language_from_string("und",-1));
                            hb_shape(font.get(),buf,nullptr,0);
                            unsigned n=0;
                            auto info=hb_buffer_get_glyph_infos(buf,&n);
                            auto offsets=hb_buffer_get_glyph_positions(buf,&n);
                            for (unsigned j=0;j<n;++j) {
                                auto byte=info[j].cluster;
                                if (clusters.empty() || clusters.back().byte!=byte) {
                                    logical[byte].push_back(clusters.size());
                                    clusters.emplace_back();
                                    auto& c=clusters.back();
                                    c.byte=byte;
                                    c.line=line;
                                    SBUInteger k=byte-start;
                                    auto cp=SBCodepointSequenceGetCodepointAt(&seq,&k);
                                    c.space=cp<=32 || hb_unicode_general_category(hb_unicode_funcs_get_default(),cp)==HB_UNICODE_GENERAL_CATEGORY_SPACE_SEPARATOR;
                                }
                                auto& c=clusters.back();
                                auto p=offsets[j];
                                if (!c.space && !info[j].codepoint) missing=true;
                                c.glyphs.push_back({info[j].codepoint,{c.advance+p.x_offset*unit,p.y_offset*unit}});
                                c.advance+=p.x_advance*unit;
                            }
                            hb_buffer_destroy(buf);
                        }
                    }
                    SBLineRelease(visual);
                }
                SBParagraphRelease(para);
                if (!len) break;
                pos+=len;
            }
            if (algo) SBAlgorithmRelease(algo);
            bool newWord=true;
            for (const auto& kv:logical) {
                bool isSpace=true;
                for (size_t idx:kv.second)
                    if (!clusters[idx].space) { isSpace=false; break; }
                if (isSpace) { newWord=true; continue; }
                if (newWord) words.push_back(0);
                newWord=false;
                const int wordIdx=int(words.size())-1;
                const int charIdx=characters++;
                const int inWordIdx=words.back()++;
                const int inLineIdx=lines.back()++;
                for (size_t idx:kv.second) {
                    auto& c=clusters[idx];
                    c.word=wordIdx;
                    c.number=charIdx;
                    c.inWord=inWordIdx;
                    c.inLine=inLineIdx;
                }
            }
            start=end+1;
        }
        text=str;
    }
};

scv::Scene Layout::make(const Face& face,const Document& doc,const Settings& s) {
    if (doc.text.size()>16384) throw std::length_error("Text length");
    if (!data || data->id!=face.id) data=std::make_shared<Data>(face);
    auto& d=*data;
    std::map<std::string,float> variation;
    for (auto& axis:face.axes)
        for (size_t i=0;i<3;++i)
            if (doc.tags[i]==axis.tag) variation[axis.tag]=axis.low+(axis.high-axis.low)*s.axes[i];
    if (variation!=d.variation) {
        std::vector<hb_variation_t> v;
        for (auto& kv:variation) v.push_back({hb_tag_from_string(kv.first.data(),4),kv.second});
        hb_font_set_variations(d.font.get(),v.data(),unsigned(v.size()));
        d.variation=variation;
        d.outlines.clear();
        d.text.clear();
    }
    missingGlyphs=false;
    if (doc.text.empty()) return Scene{};
    if (d.text!=doc.text) {
        if (d.outlines.size()>1024) d.outlines.clear();
        d.shape(doc.text);
    }
    missingGlyphs=d.missing;
    const int first=int(std::round(d.characters*s.offset));
    const int last=first+int(std::round(d.characters*s.reveal));
    auto visible=[&](const Cluster& c){return !c.space && c.number>=first && c.number<last;};
    struct Group {
        const Cluster* head=nullptr;
        std::vector<Part> parts;
        double l=1e12,r=-1e12,b=1e12,t=-1e12,advance=0,baseline=0;
        void bound(Vec p) {
            l=std::min(l,p.x); r=std::max(r,p.x);
            b=std::min(b,p.y); t=std::max(t,p.y);
        }
    };
    Topology topology;
    auto source=std::make_shared<TextSource>();
    source->utf8=doc.text;
    source->face=face.id;
    source->variations.insert(variation.begin(),variation.end());
    topology.text=source;
    std::map<int,Group> groups;
    std::map<unsigned,size_t> indices;
    const double scale=2*s.size;
    size_t cost=0;
    for (size_t begin=0;begin<d.clusters.size();) {
        auto line=d.clusters[begin].line;
        size_t end=begin;
        while (end<d.clusters.size() && d.clusters[end].line==line) ++end;
        std::vector<const Cluster*> row;
        size_t pending=0;
        for (size_t k=begin;k<end;++k) {
            auto& c=d.clusters[k];
            if (doc.reflow) {
                if (c.space) { if (!row.empty() && !pending) pending=k; continue; }
                if (!visible(c)) continue;
                if (pending) {
                    for (;pending<k && d.clusters[pending].space;++pending) row.push_back(&d.clusters[pending]);
                    pending=0;
                }
            }
            row.push_back(&c);
        }
        begin=end;
        double width=-s.tracking;
        for (auto c:row) width+=c->advance+s.tracking;
        double pen=-width*doc.horizontal*.5;
        double base=(double(d.lines.size()-1)*doc.vertical*.5-line)*s.leading-.375*(2-doc.vertical);
        for (auto c:row) {
            if (visible(*c)) {
                int key=doc.group==0?c->number:doc.group==1?c->word:doc.group==2?line:0;
                auto& g=groups[key];
                if (!g.head || c->number<g.head->number) {g.head=c;g.baseline=base*scale;}
                g.advance+=c->advance;
                for (auto glyph:c->glyphs) {
                    auto id=glyph.id;
                    if (!indices.count(id)) {
                        if (!d.outlines.count(id)) {
                            Outline outline{{},d.unit};
                            hb_font_draw_glyph(d.font.get(),id,Outline::callbacks(),&outline);
                            outline.geometry.outlineRevision=nextRevision();
                            d.outlines[id]=std::move(outline.geometry);
                        }
                        indices[id]=topology.library.size();
                        topology.library.push_back(d.outlines[id]);
                    }
                    Vec p=(Vec{pen,base}+glyph.offset)*scale;
                    const auto& geom=topology.library[indices[id]];
                    if (geom.paths.empty()) { missingGlyphs=true; continue; }
                    for (auto& path:geom.paths) {
                        if ((cost+=path.segments.size()+1)>maxPoints) throw std::length_error("Outline budget");
                        g.bound(p+path.start*scale);
                        for (auto& seg:path.segments) g.bound(p+seg.end*scale);
                    }
                    g.parts.push_back({indices[id],{scale,0,0,scale,p.x,p.y},id,c->byte});
                }
            }
            pen+=c->advance+s.tracking;
        }
    }
    std::array<std::vector<float>,std::size(attributes)> columns;
    std::vector<Vec> pivots;
    auto norm=[](int i,int n){return n<=1?.5f:float(i)/(n-1);};
    for (auto& kv:groups) {
        auto& g=kv.second;
        if (g.parts.empty()) continue;
        auto& c=*g.head;
        Vec pivot{(g.l+g.r)*.5,(g.b+g.t)*.5};
        pivots.push_back(pivot);
        for (auto& part:g.parts) {part.placement.x-=pivot.x;part.placement.y-=pivot.y;}
        topology.rows.push_back({mix((Id(doc.group)<<32)|unsigned(kv.first)),group,noParent,
            std::make_shared<const std::vector<Part>>(std::move(g.parts))});
        float values[]={norm(c.number,d.characters),norm(c.word,int(d.words.size())),norm(c.line,int(d.lines.size())),
            norm(c.inWord,d.words[c.word]),norm(c.inLine,d.lines[c.line]),float(d.words[c.word]),
            float(g.advance),float(g.r-g.l),float(g.t-g.b),float(std::clamp(.5-.5*g.baseline,0.,1.)),
            randomUnit(c.word,314),randomUnit(c.line,159)};
        for (size_t i=0;i<columns.size();++i) columns[i].push_back(values[i]);
    }
    Scene scene=Scene(std::move(topology)).transform([&](size_t k){return Transform{pivots[k]};});
    for (size_t i=0;i<columns.size();++i) {
        auto& col=columns[i];
        if (i>=5 && i<=8 && !col.empty()) {
            float peak=*std::max_element(col.begin(),col.end());
            if (peak>0) for (auto& v:col) v/=peak;
        }
        scene=scene.with(attributes[i].key,{Domain::Object,std::move(col)});
    }
    return scene;
}
}
