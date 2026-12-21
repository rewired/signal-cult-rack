from pathlib import Path
import re
import os

sdk = Path(os.environ["RACK_DIR"])
src = (sdk / "dep/include/nanovg.h").read_text()
out = r"""
#include <nanovg.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <cmath>
static FILE* file=nullptr;
static NVGcontext* target=nullptr;
extern "C" __declspec(dllexport) void scVector(NVGcontext* vg,const char* path){
 if(file) fclose(file);
 file=path?fopen(path,"wb"):nullptr;
 target=vg;
}
static void begin(NVGcontext* ctx,const char* label){
 float m[6]; nvgCurrentTransform(ctx,m);
 fprintf(file,"%s",label);
 for(float v:m)fprintf(file," %.7g",v);
}
static void writeValue(float v){fprintf(file," %.7g",v);}
static void writeValue(NVGcolor c){for(float v:c.rgba)writeValue(v);}
static void writeValue(NVGpaint p){
 writeValue(p.innerColor);writeValue(p.outerColor);
 for(float v:p.xform)writeValue(v);
 writeValue(p.radius);writeValue(p.feather);
}
"""
wraps = []
for ret, name, params in re.findall(
    r"^(void|float) (nvg\w+)\((NVGcontext\* ctx[^;]+|NVGcontext\* ctx)\);", src, re.M
):
    if (
        name[3:]
        not in "Save Restore BeginPath ClosePath Fill Stroke FillColor StrokeColor FillPaint StrokePaint StrokeWidth GlobalAlpha LineCap MoveTo LineTo BezierTo QuadTo Arc Rect RoundedRect RoundedRectVarying Circle Ellipse Text FontSize TextAlign TextLetterSpacing FontFaceId Scissor IntersectScissor ResetScissor PathWinding".split()
    ):
        continue
    wraps.append("-Wl,--wrap=" + name)
    args = [a.split()[-1].strip("*") for a in params.split(",")]
    out += (
        f'extern "C" {ret} __real_{name}({params});\nextern "C" {ret} __wrap_{name}({params})'
        + "{\n"
    )
    out += f' if(file&&ctx==target){{ begin(ctx,"{name[3:]}");'
    if name == "nvgText":
        out += r"""writeValue(x);writeValue(y);
 float b[4];float width=nvgTextBounds(ctx,x,y,string,end,b);writeValue(width);
 fputc(' ',file);for(const char* c=string;c<(end?end:string+strlen(string));++c)fprintf(file,"%02x",(unsigned char)*c);"""
    else:
        out += "".join("writeValue(" + a + ");" for a in args[1:])
    out += r""" fputc('\n',file);}""" + "\n"
    out += f" return __real_{name}(" + ",".join(args) + ");}\n"
Path("rec.cpp").write_text(out)
Path("args.txt").write_text(" ".join(wraps))
print(wraps)
