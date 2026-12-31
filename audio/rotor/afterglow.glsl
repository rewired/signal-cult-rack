// Afterglow P7/P8 carry the bipolar Sway outputs, centered at 0.5.
vec3 swayHand(vec3 c, vec2 p, float side, float signalCV, vec3 ink) {
    float aa = 1.0 / (.17 * iResolution.y);
    float deflection = clamp(2.*signalCV-1.,-1.,1.);
    float angle = side*1.04 + .76*deflection;
    vec2 axis = vec2(sin(angle),cos(angle));
    float along = dot(p,axis);
    float shaft = length(p-axis*clamp(along,.12,.825));
    float tip = length(p-axis*.825);
    float w = mix(.022,.010,clamp(along,0.,1.));
    c *= 1.-.86*max(disc(shaft,w+.016,aa),disc(tip,.073,aa));
    c += ink*(.24*exp(-30.*shaft)+.45*exp(-17.*tip));
    c = mix(c,ink,max(disc(shaft,w,aa),disc(tip,.052,aa)));
    c += vec3(.55)*disc(tip,.023,aa);
    // Fixed L/R legends remain readable as the two needles change direction.
    vec2 u = p-vec2(side*.916,.696);
    float glyph = pixel(u/.037+vec2(1.5,2.5),side<0. ? 18727. : 27565.);
    return mix(c,ink,glyph);
}
