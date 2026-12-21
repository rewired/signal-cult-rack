#pragma once
#include <tuple>
#include "../vector/include/scv/vector.hpp"

namespace typography {
struct Attribute { const char *key,*name; };
inline constexpr Attribute attributes[] = {
    {"text.character","Character"},{"text.word","Word"},{"text.line","Line"},
    {"text.inWord","In word"},{"text.inLine","In line"},{"text.wordLength","Word length"},
    {"text.advance","Advance"},{"text.width","Width"},{"text.height","Height"},
    {"text.baseline","Baseline"},{"text.randomWord","Random word"},{"text.randomLine","Random line"}
};
struct Axis { std::string tag; float low,initial,high; };
struct Face {
    std::string path, id, name, origin;
    unsigned index=0;
    std::vector<Axis> axes;
};
std::vector<Face> inspect(const std::string& path, const std::string& origin);
std::vector<Face> discover(const std::string& project,const std::vector<std::string>& local);
struct Document {
    std::string text="SIGNAL CULT", font, name;
    int group=0, horizontal=1, vertical=1;
    bool reflow=false;
    bool operator==(const Document& d) const {
        return std::tie(text,font,name,group,horizontal,vertical,reflow,tags)==
            std::tie(d.text,d.font,d.name,d.group,d.horizontal,d.vertical,d.reflow,d.tags);
    }
    std::array<std::string,3> tags{{"wght","wdth","slnt"}};
};
struct Settings {
    double size=.18,tracking=0,leading=1.15,reveal=1,offset=0;
    std::array<float,3> axes{{.5f,.5f,.5f}};
};
class Layout {
    struct Data;
    std::shared_ptr<Data> data;
public:
    bool missingGlyphs=false;
    scv::Scene make(const Face&,const Document&,const Settings&);
};
}
