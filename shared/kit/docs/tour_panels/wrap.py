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
# Rack rasterizes PanelIcon outside the plugin's wrapped NanoVG calls.
# Record its tinted Material paths before handing the image to Rack.
svg_draw = "_ZN4rack6window7svgDrawEP10NVGcontextP9NSVGimage"
wraps = ["-Wl,--wrap=" + svg_draw]
out += r"""
#include <nanosvg.h>
extern "C" void __real_SVG_DRAW(NVGcontext*, NSVGimage*);
extern "C" void __wrap_SVG_DRAW(NVGcontext* ctx, NSVGimage* image) {
    if (file && ctx == target && image && image->width == 960 && image->height == 960) {
        for (auto* shape = image->shapes; shape; shape = shape->next) {
            begin(ctx, "PanelIcon");
            for (int i = 0; i < 4; ++i)
                fprintf(file," %u", (shape->fill.color >> (8*i)) & 255u);
            for (auto* path = shape->paths; path; path = path->next) {
                fprintf(file," %d", path->npts);
                for (int i = 0; i < 2*path->npts; ++i) writeValue(path->pts[i]);
            }
            fputc('\n', file);
        }
    }
    __real_SVG_DRAW(ctx, image);
}
""".replace("SVG_DRAW", svg_draw)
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
