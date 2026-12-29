#pragma once

namespace video {
inline constexpr char telemetryImage[] = R"GLSL(// Signal Cult / Telemetry
// P1 orbit, P2 tilt, P3 zoom, P4 spacing, P5 spin, P6 divisions,
// P7 instrumentation, P8 colour. CH 0 is an optional live backdrop.
// Banks 1-4: eight individual ring offsets, depths, widths and phases.
const float turn = 6.2831853;
float ink(float d) {
    float px = max(0.0007, max(1.0/iResolution.y, 1.78/iResolution.x));
    return 1.0-smoothstep(-px,px,d);
}
float rect(vec2 p, vec2 r) {
    vec2 d = abs(p)-r;
    return ink(max(d.x,d.y));
}
mat2 rotate2(float a) { return mat2(cos(a),sin(a),-sin(a),cos(a)); }

// Binary seven-segment readout: top, middle, base, then the four uprights.
float digit(vec2 p, float v) {
    float code = v<0.5?125.0:v<1.5?96.0:v<2.5?55.0:v<3.5?103.0:
                 v<4.5?106.0:v<5.5?79.0:v<6.5?95.0:v<7.5?97.0:v<8.5?127.0:111.0;
    float h = floor(clamp(1.5-p.y/.016,0.0,2.0));
    float b = 3.0+step(p.y,0.0)+2.0*step(0.0,p.x);
    return rect(p-vec2(0,(1.0-h)*.016),vec2(.007,.0014))*mod(floor(code/exp2(h)),2.0)
         + rect(abs(p)-vec2(.009,.008),vec2(.0014,.006))*mod(floor(code/exp2(b)),2.0);
}
float number(vec2 p,float v) {
    float k = floor(p.x/.028+.5);
    float d = mod(floor(floor(v+.5)*pow(10.0,k-1.0)+.0001),10.0);
    return digit(p-vec2(.028*k,0),d)*step(abs(k),1.0);
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord/iResolution.xy;
    vec2 p = (fragCoord-.5*iResolution.xy)/min(iResolution.y,iResolution.x/1.78);
    vec3 paper = vec3(.91,.925,.91);
    vec3 hot = mix(vec3(1.,.165,.255),vec3(.11,.91,.85),smoothstep(.5,1.,iParam[7]));
    hot = mix(paper,hot,smoothstep(.0,.48,iParam[7]));
    vec3 col = vec3(.011,.013,.018);
    if(iChannelConnected.x>.5) col += .54*texture(iChannel0,uv).rgb;
    float hud = min(1.,iParam[6]*1.65);
    vec2 grid = abs(mod(p+.025,.05)-.025);
    col += hud*.24*rect(grid,vec2(.0009));
    vec2 crosshair = abs(mod(p+.1,.2)-.1);
    col += hud*.18*(rect(crosshair,vec2(.008,.0006))+rect(crosshair,vec2(.0006,.008)));

    // Orthographic tilted annuli. Keep the nearest surface at each pixel.
    float bass = max(iSpectrum(63.).x,iSpectrum(63.).y);
    float level = .5*(iRMS.x+iRMS.y);
    float zFront = -2.;
    vec2 q = p/(.52+.96*iParam[2]);
    for(int j=0;j<8;j++) {
        float f = float(j);
        float radius = .084+f*(.021+.029*iParam[3])+.028*iParam[8+j]+.032*bass;
        float phase = (iParam[0]-.5)*turn+.48*f+.16*sin(.49*iTime+f);
        float tilt = (iParam[1]-.5)*2.1+.68*sin(.41*iTime+.44*f)+.46*iParam[16+j];
        vec2 a = rotate2(phase)*q;
        a.y /= max(.18,cos(tilt));
        float r = length(a);
        float z = a.y*sin(tilt)+.01*f;
        float angle = atan(a.y,a.x+.000001)/turn+.5;
        float spin = iTime*(.008+iParam[4]*.092)*cos(f*3.14159)+iParam[32+j];
        float seg = floor(10.+iParam[5]*62.+f*2.);
        float arc = fract((angle+spin)*seg);
        float hit = iGate[1+int(mod(f,5.))];
        float thick = .003+.009*iParam[24+j]+.006*hit+.006*level;
        float edge = abs(r-radius);
        float mask = ink(edge-thick)*step(.09,arc)*step(arc,.94);
        float rail = ink(abs(r-radius-thick-.005)-.00085);
        if(z>zFront && max(mask,rail)>.01) {
            vec3 tint = mix(paper,hot,min(1.,hit+.85*step(.81,fract(angle+spin))));
            float light = .51+.32*sin(phase+angle*turn)+.35*z;
            col = mix(col,tint*(light+.32*ink(edge-thick*.72)),mask);
            col = mix(col,paper*.54,rail);
            zFront = z;
        }
    }

    vec3 overlay = vec3(0.);
    // Two scrolling peak strips, newest at the bottom.
    if(abs(p.y)<.325 && p.x<-.5) {
        float row = floor((p.y+.325)*144.);
        vec2 lr = iHistory((row+.5)/94.);
        vec2 dx = abs(p.x+vec2(.761,.628));
        float stripe = ink(abs(fract((p.y+.325)*144.)-.5)/144.-.00115);
        overlay += paper*stripe*(ink(dx.x-.047*lr.x-.001)+ink(dx.y-.047*lr.y-.001));
        overlay += .28*paper*(ink(dx.x-.0005)+ink(dx.y-.0005));
    }
    // Stereo RMS arcs and peak needles.
    for(int c=0;c<2;c++) {
        vec2 g = p-vec2(.688,.181-.362*float(c));
        float a = fract(.875-atan(g.y,g.x+.000001)/turn);
        float r = length(g);
        overlay += paper*ink(abs(r-.099)-.001)*step(a,.75);
        overlay += hot*ink(abs(r-.086)-.006)*step(a,.75*iRMS[c]);
        overlay += paper*ink(abs(r-.071)-.004)*step(a,.75)*step(.63,fract(a*48.));
        overlay += hot*rect(rotate2(turn*(a-.75*iPeak[c]))*vec2(r,0)-vec2(.052,0),vec2(.044,.0015));
        overlay += paper*ink(r-.007);
    }
    // Log-frequency analyser along the top and four eight-channel banks below.
    if(abs(p.x)<.48) {
        float t = (p.x+.48)/.96;
        float k = floor(t*80.);
        vec2 mag = iSpectrum(32.*exp2(9.*(k+.5)/80.));
        float h = .002+.066*min(1.,sqrt(max(mag.x,mag.y)));
        overlay += paper*rect(vec2(fract(t*80.)-.5,p.y-.385-h*.5),vec2(.33,h*.5));
        int lane = int(min(31.,floor(t*32.)));
        float cv = iParam[8+lane];
        overlay += mix(paper,hot,step(.49,mod(float(lane),16.)/16.))*
            rect(vec2(fract(t*32.)-.5,p.y+.444-.03*cv),vec2(.31,.001+.03*cv));
    }
    overlay += paper*number(p-vec2(.688,.405),iBPM);
    overlay += hot*number(p-vec2(.688,-.405),iBeat);
    for(int i=0;i<6;i++) {
        vec2 lamp = p-vec2(-.788+.038*float(i),.405);
        overlay += mix(paper*.16,hot,iGate[i])*rect(lamp,vec2(.013,.009));
    }
    overlay += mix(paper*.18,hot,iAudioConnected)*rect(p+vec2(.695,.405),vec2(.105,.002));
    vec2 corner = abs(p)-vec2(.837,.454);
    overlay += paper*(rect(corner+vec2(.029,0),vec2(.03,.001))+rect(corner+vec2(0,.029),vec2(.001,.03)));
    fragColor = vec4(col+hud*overlay,1.);
}
)GLSL";
inline constexpr char telemetryCV[] = R"GLSL(// Normalized analysis outputs at video frame rate.
float mainCV(int ch) {
    if (ch<2) return iPeak[ch];
    if (ch<4) return iRMS[ch-2];
    if (ch<6) return iHistory(.125)[ch-4];
    if (ch<8) return iHistory(.25)[ch-6];
    if (ch<16) {
        vec2 band = iSpectrum(62.5*exp2(float(ch-8)));
        return min(1.,max(band.x,band.y));
    }
    if (ch<22) return iGate[ch-16];
    if (ch==22) return min(1.,iBPM/300.);
    if (ch==23) return iBeat/16.;
    vec2 past = iHistory(float(ch-24)/8.);
    return max(past.x,past.y);
}
)GLSL";
} // namespace video
