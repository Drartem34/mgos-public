#version 300 es
// mgOS «Рідке скло» v3 — Алмаз: n_d=2.417, V_d=55.3. Згенеровано mgset/liquid_shader.py — не редагувати.
precision highp float;
in vec2 v_texcoord;
uniform sampler2D tex;
out vec4 fragColor;

const vec2  RES   = vec2(1920.00000, 1080.00000);
const int   NREG  = 4;
const vec4  RECT[4] = vec4[](
    vec4(0.0, 0.0, 1920.0, 42.0),
    vec4(802.0, 1010.0, 317.0, 62.0),
    vec4(470.0, 196.0, 980.0, 660.0),
    vec4(13.0, 50.0, 1894.0, 948.0));
const float RAD[4] = float[](10.00, 20.00, 15.00, 15.00);
const float RIM[4] = float[](0.0, 1.0, 1.0, 1.0);
const vec3  IOR   = vec3(2.40419, 2.41700, 2.42981);
const float DEPTH = 18.90000;
const float BEZEL = 8.82000;
const float ROUGH = 0.00000;
const float FRES  = 0.94500;

float sdRound(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + r;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}
float sdi(int i, vec2 px) {
    vec2 b = RECT[i].zw * 0.5;
    return sdRound(px - RECT[i].xy - b, b, RAD[i]);
}
float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }

// Довжина зсуву назовні (px) для одного каналу: Снелліус на опуклій грані + проходження товщини
vec2 trace(vec3 nrm, float eta, float thick) {
    vec3 T = refract(vec3(0.0, 0.0, -1.0), nrm, 1.0 / eta);
    float len = length(T.xy) / max(-T.z, 0.05) * thick;
    vec3 E = refract(T, vec3(0.0, 0.0, 1.0), eta);
    return vec2(len, dot(E, E) < 1e-6 ? 1.0 : 0.0);   // y — прапор повного внутрішнього відбиття
}

void main() {
    vec4 base = texture(tex, v_texcoord);
    if (DEPTH <= 0.0) { fragColor = base; return; }
    vec2 px = v_texcoord * RES;
    int ri = -1; float d = 1.0;
    for (int i = 0; i < NREG; i++) {                 // перший (верхній) шар, що містить піксель
        float di = sdi(i, px);
        if (di <= 0.0) { ri = i; d = di; break; }
    }
    if (ri < 0 || RIM[ri] < 0.5) { fragColor = base; return; }
    vec2 b = RECT[ri].zw * 0.5;
    float bz = min(BEZEL, 0.35 * min(b.x, b.y));
    if (-d >= bz) { fragColor = base; return; }     // середина: без спотворення, лише блюр Hyprland

    vec2 g = vec2(sdi(ri, px + vec2(1, 0)) - sdi(ri, px - vec2(1, 0)),
                  sdi(ri, px + vec2(0, 1)) - sdi(ri, px - vec2(0, 1)));
    g = length(g) > 1e-4 ? normalize(g) : vec2(0.0, -1.0);   // нормаль назовні
    float x = clamp(-d / bz, 0.0, 1.0);                       // 0 — край, 1 — початок пласкої частини
    float h = sqrt(max(1.0 - (1.0 - x) * (1.0 - x), 0.0));
    float slope = (1.0 - x) / max(h, 0.1);
    vec3 nrm = normalize(vec3(g * slope, 1.0));
    if (ROUGH > 0.0) {
        vec2 j = vec2(hash(floor(px * 0.5)), hash(floor(px * 0.5) + 17.0)) - 0.5;
        nrm = normalize(nrm + vec3(j * ROUGH, 0.0));
    }
    float thick = DEPTH * (0.35 + 0.65 * (1.0 - x));
    float edge = -d + 1.5;                                    // вибірка завжди за межею — фон, не вміст
    vec2 tr = trace(nrm, IOR.r, thick), tg = trace(nrm, IOR.g, thick), tb = trace(nrm, IOR.b, thick);
    vec2 uv = v_texcoord, gs = g / RES;
    vec3 col = vec3(texture(tex, clamp(uv + gs * (edge + tr.x), 0.0, 1.0)).r,
                    texture(tex, clamp(uv + gs * (edge + tg.x), 0.0, 1.0)).g,
                    texture(tex, clamp(uv + gs * (edge + tb.x), 0.0, 1.0)).b);
    if (ROUGH > 0.0) col = mix(col, vec3(dot(col, vec3(0.299, 0.587, 0.114))), ROUGH * 0.3) + ROUGH * 0.05;

    float cosT = clamp(nrm.z, 0.0, 1.0);
    float R0 = pow((IOR.g - 1.0) / (IOR.g + 1.0), 2.0);
    float F = R0 + (1.0 - R0) * pow(1.0 - cosT, 5.0);
    float tir = max(tr.y, max(tg.y, tb.y));
    col = mix(col, vec3(0.93, 0.96, 1.0), clamp(F * FRES + tir * 0.12 * FRES, 0.0, 0.7));
    float spec = pow(max(dot(nrm, normalize(vec3(-0.5, -0.6, 0.62))), 0.0), 40.0) * (1.0 - x);
    col += spec * 0.5 * FRES;
    float a = smoothstep(0.0, 1.0, -d);                       // м'який перехід на самому контурі
    fragColor = vec4(mix(base.rgb, col, a), base.a);
}
