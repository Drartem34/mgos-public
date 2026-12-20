#version 300 es
// mgOS «Рідке скло» v4 — Скло (крон BK7): n_d=1.517, V_d=64.2. Згенеровано mgset/liquid_shader.py — не редагувати.
// Лінза — скляна пластина ПІД вікном/віджетом, трохи більша за нього: видно лише її грань ЗОВНІ контуру.
precision highp float;
in vec2 v_texcoord;
uniform sampler2D tex;
out vec4 fragColor;

uniform int  lg_n;            // кількість областей (плагін mgos-glass, кожен кадр)
uniform vec4 lg_rect[32];      // x, y, w, h — фізичні px монітора, зверху-вниз; порядок — від верхнього шару
uniform vec4 lg_par[32];       // radius, alpha, level (0 тайл, 1 плав., 2 віджет), rim
uniform vec2 lg_res;
uniform float lg_scale;         // масштаб монітора (BEZEL/DEPTH задані в логічних px)

const vec3  IOR   = vec3(1.48881, 1.51700, 1.54519);
const float DEPTH = 28.08000;
const float BEZEL = 6.60000;
const float DSP   = 0.31153;   // розкид зміщення R/B відносно G (дисперсія)
const float ROUGH = 0.00000;
const float FACET = 0.00000;
const float FRES  = 1.02000;
const bool  WHOLE = false;   // «Матеріал на все вікно»: колірні властивості матеріалу по всій площі (без зсуву UV)

float sdRound(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + r;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}
float sdi(int i, vec2 px) {
    vec2 b = lg_rect[i].zw * 0.5;
    return sdRound(px - lg_rect[i].xy - b, b, lg_par[i].x);
}
float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
vec3 wholeFx(vec3 col, vec2 px, int ri, float din, vec2 g, float bz) {
    // лише колір/яскравість — вибірка текстури НЕ зміщується, текст вікна на місці
    float t = exp(-din / (bz * 5.0));                                   // градієнт від краю вглиб
    vec2 uv = (px - lg_rect[ri].xy) / max(lg_rect[ri].zw, vec2(1.0));
    float R0 = pow((IOR.g - 1.0) / (IOR.g + 1.0), 2.0);
    col = mix(col, vec3(1.0), clamp(R0 * FRES * 1.2 * t, 0.0, 0.12));   // Френель-серпанок від краю
    float dg = (uv.x + uv.y) * 0.5;
    col += vec3(exp(-pow((dg - 0.14) / 0.16, 2.0)) * 0.05 * FRES);      // діагональний блік (світло зверху-ліворуч)
    float lit = dot(g, normalize(vec2(-0.55, -0.83)));
    col += vec3(0.9, 0.25, -0.5) * lit * DSP * 0.10 * t * FRES;         // тонована дисперсійна підсвітка
    if (ROUGH > 0.0) {
        float lum = dot(col, vec3(0.299, 0.587, 0.114));
        col = mix(col, vec3(lum), ROUGH * 0.3) + ROUGH * 0.05;
        col += (hash(floor(px)) - 0.5) * ROUGH * 0.10;                   // зерно інею
    }
    return col;
}

float trace(vec3 nrm, float eta, float thick) {          // Снелліус: зсув (px) крізь товщину пластини
    vec3 T = refract(vec3(0.0, 0.0, -1.0), nrm, 1.0 / eta);
    return length(T.xy) / max(-T.z, 0.05) * thick;
}

void main() {
    vec4 base = texture(tex, v_texcoord);
    int n = min(lg_n, 32);
    if (n <= 0 || DEPTH <= 0.0 || lg_res.x < 1.0) { fragColor = base; return; }
    vec2 px = v_texcoord * lg_res;
    float sc = lg_scale > 0.0 ? lg_scale : 1.0;
    float BZ = BEZEL * sc;

    // v4.1: скло лежить ПІД вікном/віджетом, рівно в його контурі — назовні НІЧОГО не малюється (без відступів).
    // Видно лише тонку грань по внутрішньому краю верхньої області, що містить піксель.
    int ri = -1; float d = 0.0, din = 0.0; bool inner = false;
    for (int i = 0; i < n; i++) {
        float di = sdi(i, px);
        float bzi = min(BZ, 0.7 * max(lg_par[i].x, 2.0));    // грань не ширша за 70% радіуса — інакше сингулярність нормалі в кутах («крапки»)
        if (di < 0.0) { if (lg_par[i].w > 0.5 && (WHOLE || -di < bzi)) { ri = i; d = -di; BZ = bzi; din = -di; inner = -di >= bzi; } break; }
    }
    if (ri < 0) { fragColor = base; return; }
    if (inner) {   // «на все вікно»: глибше за грань — лише колірні властивості матеріалу
        vec2 gi = vec2(sdi(ri, px + vec2(2, 0)) - sdi(ri, px - vec2(2, 0)), sdi(ri, px + vec2(0, 2)) - sdi(ri, px - vec2(0, 2)));
        gi = length(gi) > 1e-4 ? normalize(gi) : vec2(0.0, -1.0);
        fragColor = vec4(mix(base.rgb, clamp(wholeFx(base.rgb, px, ri, din, gi, BZ), 0.0, 1.0), lg_par[ri].y), base.a);
        return;
    }
    d = BZ - d;                                          // далі як раніше: x=0 — у глибині, x=1 — на самому краю

    vec2 g = vec2(sdi(ri, px + vec2(2, 0)) - sdi(ri, px - vec2(2, 0)),
                  sdi(ri, px + vec2(0, 2)) - sdi(ri, px - vec2(0, 2)));
    g = length(g) > 1e-4 ? normalize(g) : vec2(0.0, -1.0);   // нормаль назовні
    float x = clamp(d / BZ, 0.0, 1.0);                        // 0 — край вікна, 1 — край пластини
    float h = sqrt(max(1.0 - x * x, 0.0));                    // опукла кромка (чверть кола)
    float xs = x;
    if (FACET > 0.5) xs = (floor(x * FACET) + 0.5) / FACET;   // огранка: плоскі грані замість плавного заокруглення
    float hs = sqrt(max(1.0 - xs * xs, 0.0));
    float slope = xs / max(hs, 0.12);
    vec3 nrm = normalize(vec3(g * slope, 1.0));
    if (ROUGH > 0.0) {
        vec2 j = vec2(hash(floor(px * 0.5)), hash(floor(px * 0.5) + 17.0)) - 0.5;
        nrm = normalize(nrm + vec3(j * ROUGH, 0.0));
    }
    float thick = DEPTH * sc * (0.25 + 0.75 * h);
    vec2 gs = g / lg_res;                                      // вибірка ще далі НАЗОВНІ — фон, не вміст вікна
    float off = max(trace(nrm, IOR.g, thick), din + 3.0 * sc);   // вибірка завжди ЗА краєм вікна: не чіпляємо власний край/вміст (крапки на заокругленнях)                       // зміщення для зеленого; R і B — з розкидом (RGB split)
    vec3 col = vec3(texture(tex, clamp(v_texcoord + gs * off * (1.0 - DSP), 0.0, 1.0)).r,
                    texture(tex, clamp(v_texcoord + gs * off, 0.0, 1.0)).g,
                    texture(tex, clamp(v_texcoord + gs * off * (1.0 + DSP), 0.0, 1.0)).b);
    if (ROUGH > 0.0) col = mix(col, vec3(dot(col, vec3(0.299, 0.587, 0.114))), ROUGH * 0.3) + ROUGH * 0.05;

    float cosT = clamp(nrm.z, 0.0, 1.0);
    float R0 = pow((IOR.g - 1.0) / (IOR.g + 1.0), 2.0);
    float F = R0 + (1.0 - R0) * pow(1.0 - cosT, 3.0);
    col = mix(col, vec3(1.0), clamp(F * FRES * 0.55, 0.0, 0.5));          // Френель: край відбиває світло сильніше
    // фаска: скошена смужка по краю з напрямним освітленням (світла зверху-ліворуч, тінь знизу-праворуч)
    float chamf = smoothstep(0.55, 0.75, x) * (1.0 - smoothstep(0.93, 1.0, x));
    float lit = dot(g, normalize(vec2(-0.55, -0.83)));
    col += vec3(1.0) * chamf * max(lit, 0.0) * 0.30 * FRES;
    col *= 1.0 - chamf * max(-lit, 0.0) * 0.22;
    col += vec3(1.0) * smoothstep(0.80, 1.0, x) * 0.30 * FRES * F;   // Френель: білий блік по самому контуру
    float e = (1.0 - x) * BZ;                                               // відстань до краю вікна у px
    col += vec3(1.0) * exp(-e * e / 2.4) * 0.22 * FRES;                      // тонка кромка: гаусс ≈1.2 px, без сходинок на заокругленнях
    if (FACET > 0.5) {   // «іскри» на ребрах огранки + світліші грані, що дивляться на світло
        float ef = abs(fract(x * FACET) - 0.5) * 2.0;
        col += vec3(1.0) * smoothstep(0.86, 1.0, ef) * 0.30 * FRES * step(0.12, x);
        col += vec3(1.0) * max(lit, 0.0) * 0.10 * FRES * step(0.12, x);
    }
    float spec = pow(max(dot(nrm, normalize(vec3(-0.5, -0.6, 0.62))), 0.0), 30.0);
    col += vec3(spec * 0.12 * FRES);
    if (WHOLE) col = wholeFx(col, px, ri, din, g, BZ);
    float a = lg_par[ri].y * smoothstep(0.0, 0.2, x) * smoothstep(0.0, 1.5, din);   // + згладжений зовнішній край                  // fade разом з вікном; плавно в глибину
    fragColor = vec4(mix(base.rgb, clamp(col, 0.0, 1.0), a), base.a);
}
