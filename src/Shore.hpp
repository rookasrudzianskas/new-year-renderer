#pragma once

// The far bank is its own cylindrical environment layer. Coordinates inside the
// painter are milliradians, i.e. roughly metres on a bank one kilometre away.
// Keep it linear and premultiplied so mip filtering preserves the treetops.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <cstdint>

namespace far_bank {
struct RGB {
    float r, g, b;
    RGB operator+(RGB q) const { return {r + q.r, g + q.g, b + q.b}; }
    RGB operator*(float s) const { return {r * s, g * s, b * s}; }
};

inline float saturate(float t) { return std::clamp(t, 0.f, 1.f); }
inline float blend(float a, float b, float t) { return a + t * (b - a); }
inline float sq(float x) { return x * x; }
inline float hill(float x, float center, float width) {
    return std::exp(-sq((x - center) / width));
}
inline uint32_t mixBits(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}
inline float lattice(int x, int y) {
    return static_cast<float>(mixBits(x * 0x9e3779b9u + y * 0xb73ab043u) >> 8)
           * (2.f / 16777216.f) - 1.f;
}
inline float noise(float x, float y) {
    float a = std::floor(x), b = std::floor(y);
    x -= a;
    y -= b;
    x *= x * (3.f - 2.f * x);
    y *= y * (3.f - 2.f * y);
    const int i = int(a), j = int(b);
    return blend(blend(lattice(i, j), lattice(i+1, j), x),
                 blend(lattice(i, j+1), lattice(i+1, j+1), x), y);
}

struct Painter {
    float *rgba;
    int w, h;
    float sx, sy;
    uint32_t state = 0x8e43911du;

    float rnd() {
        state = state * 1664525u + 1013904223u;
        return float(state >> 8) * (1.f / 16777216.f);
    }
    float range(float a, float b) { return blend(a, b, rnd()); }
    float u(float x) const { return x * sx + 0.5f * w; }
    float v(float y) const { return y * sy; }
    static void over(float *p, RGB c, float a) {
        p[0] += a * (c.r - p[0]);
        p[1] += a * (c.g - p[1]);
        p[2] += a * (c.b - p[2]);
        p[3] += a * (1.f - p[3]);
    }

    // One scanline, integrating the partial coverage at both ends.
    void span(int j, float left, float right, RGB c, float opacity = 1.f) {
        if (j < 0 || j >= h) return;
        float a = u(left), b = u(right);
        const int stop = std::min(int(std::ceil(b)), w);
        for (int i = std::max(int(std::floor(a)), 0); i < stop; ++i) {
            float coverage = saturate(std::min(i + 1.f, b) - std::max(float(i), a));
            over(rgba + 4*(j*w+i), c, coverage*opacity);
        }
    }

    void rect(float x, float y, float width, float height, RGB c) {
        float a = v(y), b = v(y+height);
        for (int j = int(std::floor(a)); j < b; ++j) {
            span(j, x, x + width, c, saturate(std::min(j+1.f,b) - std::max(float(j),a)));
        }
    }

    // Integrated lamp cores plus the small amount of spill on the surrounding
    // architecture. Long-range veiling glare is handled by the camera.
    void light(float x, float y, float radius, RGB c) {
        float mid = u(x), alt = v(y);
        float dx = std::max(.58f, sx * radius), dy = std::max(.58f, sy * radius);
        c = c * (radius * radius * sx * sy / (dx * dy));
        for (int j = std::max(0,int(alt-3*dy)); j < std::min(alt+3*dy, float(h)); ++j) {
            float yy = sq((j+.5f-alt)/dy);
            for (int i = std::max(0,int(mid-3*dx)); i < std::min(mid+3*dx, float(w)); ++i) {
                float *p = rgba + 4*(j*w+i);
                float e = std::exp(-.5f * (sq((i+.5f-mid)/dx) + yy)) * p[3];
                p[0] += c.r*e; p[1] += c.g*e; p[2] += c.b*e;
            }
        }
    }

    static float profile(int k, float x) {
        // The three headlands overlap in projection. The lowest saddle sits
        // above the village, leaving open sky just above the church.
        float y = k == 0 ? 56 + 24*hill(x,-486,196) + 10*hill(x,-284,107)
                          - 18*hill(x,171,168) + 22*hill(x,596,202)
                : k == 1 ? 28 + 22*hill(x,-654,132) + 15*hill(x,-136,154)
                          - 9*hill(x,342,112) + 16*hill(x,517,167)
                         : 4 + 19*hill(x,-565,120) + 9*hill(x,-390,186)
                          + 13*hill(x,-66,72) + 5*hill(x,257,105)
                          + 12*hill(x,630,166);
        float n = 0.f;
        for (int a=0; a<7; ++a)
            n += noise(std::ldexp(x/112.f,a),7.f+13*k+a) * std::pow(.54f,a);
        return std::max(2.f, y + (k==0?8.f:k==1?5.f:2.2f)*n);
    }

    void fir(float x, float y, float height, RGB tint) {
        float slope = range(-.094f,.074f);
        float radius = height*range(.086f,.224f);
        float skirt = range(.04f,.36f);
        float parity = range(0.f,1.f);
        float whorls = range(5,12);
        float variation = range(.7f,1.3f);
        float seed = range(16.f,954.f);
        for (int j = int(std::max(0.f, v(y))); j < v(y+height); ++j) {
            float t = saturate(((j+.5f)/sy-y)/height);
            float mid = x + slope * t * height;
            float b = radius * std::pow(1.f-t,.72f) * saturate((t-skirt)*9.f);
            float p = whorls*t + parity;
            float left = (.77f - .49f*(p-std::floor(p))) * (1.f+.42f*noise(seed,t*72));
            float right = (.79f - .23f*std::abs(2*(p-std::floor(p))-1)) *
                          (1.f+.48f*noise(seed+3,t*72));
            float stem = .012f * height * (1.3f-t);
            span(j,mid-stem-b*left,mid+stem+b*right,tint*(variation*(.77f+.37f*t)));
        }
    }

    void ridge(int k, RGB tint, float canopy) {
        for (int i=0; i<w; ++i) {
            float x = (i+.5f-w*.5f)/sx;
            float y = profile(k,x);
            float overcast = .94f + .065f*noise(x*.034f, k+4.f);
            for (int j=0; j<y*sy && j<h; ++j) {
                float alt = (j+.5f)/sy;
                // Low valley haze and clumps of trees receding up the slope.
                float n = noise(x*.22f + k*7, alt*.66f);
                float m = noise(x*1.6f, alt*2.9f);
                float haze = .22f*(1.f-saturate(alt/y));
                float a = saturate(y*sy-j);
                over(rgba+4*(j*w+i), tint*(overcast + haze + .061f*n + .044f*m), a);
            }
        }
        for (float x=-1253.f; x<1253; x+=canopy*range(.031f,.166f)) {
            float base = profile(k,x);
            float clump = .78f + .19f*noise(x*.083f,12.f+k) + .21f*noise(x*.43f,8.f+k);
            float size = canopy*clump*range(.42f,1.46f);
            fir(x,base-size*range(.15f,.61f),size,tint);
        }
    }

    RGB lamp() {
        float t = rnd();
        if (t < .044f) return {.45f,.68f,1.f};
        if (t < .15f) return {1.f,.85f,.63f};
        if (t < .42f) return {1.f,.56f,.24f};
        return {1.f,range(.29f,.42f),range(.078f,.16f)};
    }

    void post(float x, float y, float s, float power) {
        float top = y + range(2.5f,5.1f)*s;
        rect(x-.055f*s,y,.11f*s,top-y,{.0008f,.0011f,.0019f});
        RGB l = lamp() * power;
        light(x,top,.16f*s,l);
        light(x,top,.85f*s,l*.011f);
        light(x,top,4.7f*s,l*.00112f);
    }

    // Two visible facades with foreshortened window bays, a gable, and a
    // separate slate roof. Some homes are dark, some have a whole floor lit.
    void house(float x, float y, float s, float occupancy) {
        int stories = rnd()<.5f ? 1 : rnd()<.82f ? 2 : 3;
        float width = range(6.6f,14.f)*s;
        float top = y + (stories*2.81f+.38f)*s;
        float gable = width*range(.22f,.82f);
        float rise = s*range(1.38f,3.8f);
        float a = x-width*.5f, b=x+width*.5f;
        bool left = rnd() < .5f;
        float split = left?a+gable:b-gable;
        float peak = left?a+gable*.5f:b-gable*.5f;
        float eaves = .35f*s;
        RGB sky{.00125f,.00213f,.00375f};
        float ambient = range(.58f,1.7f);
        RGB wall = sky*ambient + RGB{1.f,.57f,.23f}*(.0038f*sq(sq(rnd())));
        RGB gfront = wall*range(.42f,1.31f);
        RGB roof = sky*range(.39f,1.08f);
        rect(a,y,split-a,top-y,left?gfront:wall);
        rect(split,y,b-split,top-y,left?wall:gfront);
        if (rnd()<.44f) rect(range(a+.2f*width,b-.2f*width),top,.57f*s,1.18f*rise,roof);
        for (int j=int(v(top)); j<v(top+rise); ++j) {
            float t = saturate(((j+.5f)/sy-top)/rise);
            float inset = (.5f*gable+eaves)*t;
            span(j,a-eaves+inset,b+eaves-inset,roof);
            float d = (.5f*gable)*(1.f-t);
            span(j,peak-d,peak+d,gfront*.78f);
        }
        RGB lightTint = lamp();
        for (int f=0; f<2; ++f) {
            float start = f==0?a:split, end=f==0?split:b;
            int bays = std::max(1,int((end-start)/(s*range(1.63f,2.96f))));
            float gap = (end-start)/bays;
            for (int row=0; row<stories; ++row) {
                float on = rnd()<.13f?.79f:occupancy;
                for (int i=0; i<bays; ++i) {
                    float xx = start+gap*(i+.5f);
                    float yy = top-(1.4f+2.81f*row)*s;
                    float wd = gap*range(.23f,.42f), ht=s*range(.78f,1.41f);
                    bool lit = rnd()<on;
                    RGB pane = lit ? lightTint*(.041f+1.68f*sq(sq(rnd())))
                                   : sky*range(.26f,.49f);
                    rect(xx-wd*.5f,yy-ht*.5f,wd,ht,pane);
                    if (lit) light(xx,yy,s*1.22f,pane*.024f);
                }
            }
        }
    }

    void branch(float x0, float y0, float len, float angle, float radius, int order) {
        RGB bark{.00068f,.00126f,.00218f};
        float x1=x0+len*std::sin(angle), y1=y0+len*std::cos(angle);
        int n=std::max(1,int(len*std::max(sx,sy)));
        for (int j=0; j<=n; ++j) {
            float t=float(j)/n;
            float r=radius*(1.f-.29f*t);
            rect(blend(x0,x1,t)-r,blend(y0,y1,t)-r,r*2.f,2.f*r,bark);
        }
        if (!order) return;
        float next = len*range(.54f,.90f);
        branch(x1,y1,next,angle+range(-.28f,.22f),radius*.68f,order-1);
        for (float side : {-1.f,1.f}) {
            float t=range(.53f,.99f);
            float twig = len*range(.48f,.89f);
            branch(blend(x0,x1,t),blend(y0,y1,t),twig,
                   angle+side*range(.25f,.94f),radius*.59f,order-1);
        }
    }

    static float street(float x, float y) {
        return 3.f*noise(x*.08f,y) + 7.f*noise(x*.029f,y*.8f);
    }

    // A shadowed terrace under each row of houses follows the curve of
    // the road and falls away into the forest at both ends.
    void bank(float center, float y, float width, float scale) {
        RGB sky{.00125f,.00221f,.00398f};
        for (int i=std::max(0,int(u(center-.5f*width-36*scale)));
             i<w && i<u(center+.5f*width+36*scale); ++i) {
            float x = (i+.5f-.5f*w)/sx;
            float dx = std::max(0.f,std::abs(x-center)-.5f*width);
            float road = street(x,y);
            float top = (y + scale*(road+1.5f+.34f*noise(x*1.1f,38)))
                         * hill(dx,0,32*scale);
            for (int j=0; j<top*sy && j<h; ++j) {
                float alt=(j+.5f)/sy;
                float n = noise(x*.4f,alt*1.7f);
                float attenuation = saturate((top-alt)/(scale*3.f));
                float a = saturate((top*sy-j)/(sy*scale*2.f))*(.82f+.15f*n);
                over(rgba+4*(j*w+i),sky*(1.15f-.57f*attenuation+.29f*n),a);
            }
        }
    }

    void village(float center, float y, float width, float scale, float occupancy) {
        bank(center,y,width,scale);
        for (float x=center-width*.5f; x<center+width*.5f; x+=range(9,24)*scale) {
            float slope = street(x,y);
            float alt = std::max(.28f,y + scale*(slope + range(-.4f,1.25f)));
            float size = scale*range(.76f,1.16f);
            if (rnd()<.78f) house(x,alt,size,occupancy);
            if (rnd()<.33f) post(x+size*5,alt,size,range(.7f,4.35f));
            if (rnd()<.66f) fir(x+size*6,alt-1.f,size*range(4.f,10.f),
                               {.00091f,.00167f,.00291f});
        }
    }

    void steeple(float x, float y, float s) {
        // A single landmark for scale, tucked into the houses on the slope.
        RGB wall{.011f,.0066f,.0042f}, slate{.0008f,.0012f,.0024f};
        float r=2.19f*s, ledge=y+12.f*s, top=ledge+8.5f*s;
        rect(x-r,y,2*r,ledge-y,wall);
        rect(x+.33f*r,y,.67f*r,ledge-y,wall*.45f);
        rect(x-r*1.14f,ledge-s*.5f,2.28f*r,s*.5f,slate);
        for (int i=-1;i<=1;i++) rect(x-r*(.45f+.35f*i),ledge-2.8f*s,.38f*s,s*1.68f,slate);
        for (int j=int(v(ledge)); j<=v(top); ++j) {
            float d=1.16f*r*std::pow(saturate((top-j/sy)/(top-ledge)),1.28f);
            span(j,x-d,x+d,slate);
        }
        rect(x-.068f*s,top-.62f*s,.14f*s,2.09f*s,slate);
        light(x-.58f*s,ledge-4.28f*s,.48f*s,{.91f,.41f,.112f});
        light(x,y+3*s,4*s,{.018f,.006f,.0015f});
        light(x,y+5*s,16*s,{.0018f,.00065f,.00018f});
    }

    void draw() {
        std::fill_n(rgba, std::size_t(w)*h*4, 0.f);
        ridge(0,{.00397f,.00792f,.0141f},3.45f);
        ridge(1,{.00238f,.00463f,.00834f},5.38f);
        village(-431,19,83,.26f,.19f);
        village(478,17,50,.28f,.22f);
        village(208,15,62,.32f,.11f);
        ridge(2,{.00112f,.00218f,.00396f},8.9f);

        // Gaps between settlements let the wooded points come right down to
        // the water. Buildings and lights on lower streets occlude upper ones.
        village(-585,11,45,.38f,.22f);
        village(-390,8,90,.52f,.26f);
        village(-86,4,36,.48f,.19f);
        village(292,11,137,.38f,.16f);
        village(258,7.3f,98,.51f,.21f);
        steeple(256,6.1f,.72f);
        village(293,4.1f,155,.53f,.21f);
        village(560,7,56,.56f,.32f);
        village(-915,1,76,.72f,.24f);
        village(-582,.5f,88,.78f,.21f);
        village(-361,1.1f,132,.78f,.24f);
        village(-274,.12f,31,.56f,.22f);
        village(3,.8f,86,.65f,.18f);
        village(133,.94f,47,.65f,.23f);
        village(281,.96f,110,.75f,.19f);
        village(468,.6f,52,.52f,.19f);
        village(610,.57f,83,.64f,.19f);
        village(917,.52f,112,.77f,.21f);
        for (float x=-1256; x<1255; x+=range(.58f,2.32f)) {
            float group = saturate(.59f + .87f*noise(x/51,28.f)+.31f*noise(x/11,36.f));
            group *= 1.f-.8f*hill(x,251,90);
            if (rnd()>.16f+group*.91f) continue;
            float size=range(5,21)*(.25f+group);
            fir(x,range(-2.f,.42f),size,{.00052f,.00106f,.00207f});
        }

        state=0x9c5e1u;
        for (float x=-1248.f; x<1250; x+=range(7,28)) {
            float height=range(.79f,4.91f);
            if (x>215 && x<313) height*=.44f;
            branch(x,-.3f,height,range(-.31f,.29f),height*.043f,5);
        }

        for (float x : {-491.f,-318.f,22.f,202.f,326.f,583.f}) {
            float length = range(11.f,31.f);
            rect(x,0,length,.51f,{.0013f,.0021f,.0037f});
            for (float dx=0;dx<length;dx+=range(6.8f,10.f))
                post(x+dx,.41f,.72f,range(.56f,4.91f));
        }
    }
};
} // namespace far_bank

// Sample at uv = (0.5 + azimuth / 2.5, elevation / 0.15625) in radians.
// Row zero is the waterline. The image fades to transparent above the forest.
inline void makeShore(float *rgba, int w, int h) {
    far_bank::Painter{rgba,w,h,w/2500.f,h/156.25f}.draw();
}
