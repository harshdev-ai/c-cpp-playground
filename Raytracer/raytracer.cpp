#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

struct Vec {
    double x = 0, y = 0, z = 0;
    Vec operator+(const Vec& b) const { return {x + b.x, y + b.y, z + b.z}; }
    Vec operator-(const Vec& b) const { return {x - b.x, y - b.y, z - b.z}; }
    Vec operator-() const { return {-x, -y, -z}; }
    Vec operator*(double s) const { return {x * s, y * s, z * s}; }
    Vec operator*(const Vec& b) const { return {x * b.x, y * b.y, z * b.z}; }
    Vec operator/(double s) const { return *this * (1.0 / s); }
    double dot(const Vec& b) const { return x * b.x + y * b.y + z * b.z; }
    Vec cross(const Vec& b) const {
        return {y * b.z - z * b.y, z * b.x - x * b.z, x * b.y - y * b.x};
    }
    double len2() const { return dot(*this); }
    double len() const { return std::sqrt(len2()); }
    Vec norm() const { return *this / len(); }
};

struct Rng {
    uint64_t s;
    double next() {
        uint64_t z = (s += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return ((z ^ (z >> 31)) >> 11) * (1.0 / 9007199254740992.0);
    }
    double range(double a, double b) { return a + (b - a) * next(); }
};

static Vec rand_unit(Rng& r) {
    for (;;) {
        Vec v{r.range(-1, 1), r.range(-1, 1), r.range(-1, 1)};
        double l2 = v.len2();
        if (l2 > 1e-12 && l2 <= 1.0) return v / std::sqrt(l2);
    }
}

static Vec reflect(const Vec& v, const Vec& n) {
    return v - n * (2.0 * v.dot(n));
}

static Vec refract(const Vec& uv, const Vec& n, double eta) {
    double ct = std::min((-uv).dot(n), 1.0);
    Vec perp = (uv + n * ct) * eta;
    Vec para = n * (-std::sqrt(std::fabs(1.0 - perp.len2())));
    return perp + para;
}

static double schlick(double cos, double ior) {
    double r0 = (1.0 - ior) / (1.0 + ior);
    r0 *= r0;
    return r0 + (1.0 - r0) * std::pow(1.0 - cos, 5.0);
}

struct Ray { Vec o, d; Vec at(double t) const { return o + d * t; } };

enum MatType { DIFF, METAL, GLASS };

struct Mat {
    MatType type;
    Vec albedo;
    double p;
};

struct Sphere {
    Vec c;
    double r;
    Mat m;
};

struct Hit {
    double t;
    Vec p, n;
    bool front;
    const Mat* m;
};

static bool hit_scene(const Ray& r, const std::vector<Sphere>& w, double tmin, double tmax, Hit& rec) {
    bool hit = false;
    double best = tmax;
    for (const auto& s : w) {
        Vec oc = r.o - s.c;
        double a = r.d.len2();
        double hb = oc.dot(r.d);
        double c = oc.len2() - s.r * s.r;
        double disc = hb * hb - a * c;
        if (disc < 0) continue;
        double sq = std::sqrt(disc);
        double t = (-hb - sq) / a;
        if (t < tmin || t > best) {
            t = (-hb + sq) / a;
            if (t < tmin || t > best) continue;
        }
        best = t;
        rec.t = t;
        rec.p = r.at(t);
        Vec out = (rec.p - s.c) / s.r;
        rec.front = r.d.dot(out) < 0;
        rec.n = rec.front ? out : -out;
        rec.m = &s.m;
        hit = true;
    }
    return hit;
}

static Vec trace(Ray r, const std::vector<Sphere>& w, int depth, Rng& rng) {
    Vec atten{1, 1, 1};
    for (int d = 0; d < depth; ++d) {
        Hit h;
        if (!hit_scene(r, w, 0.001, 1e9, h)) {
            Vec u = r.d.norm();
            double k = 0.5 * (u.y + 1.0);
            Vec sky = Vec{1, 1, 1} * (1.0 - k) + Vec{0.5, 0.7, 1.0} * k;
            return atten * sky;
        }
        const Mat& m = *h.m;
        if (m.type == DIFF) {
            Vec dir = h.n + rand_unit(rng);
            if (dir.len2() < 1e-12) dir = h.n;
            atten = atten * m.albedo;
            r = {h.p, dir};
        } else if (m.type == METAL) {
            Vec ref = reflect(r.d.norm(), h.n) + rand_unit(rng) * m.p;
            if (ref.dot(h.n) <= 0) return {0, 0, 0};
            atten = atten * m.albedo;
            r = {h.p, ref};
        } else {
            double eta = h.front ? (1.0 / m.p) : m.p;
            Vec u = r.d.norm();
            double ct = std::min((-u).dot(h.n), 1.0);
            double st = std::sqrt(1.0 - ct * ct);
            Vec dir = (eta * st > 1.0 || schlick(ct, eta) > rng.next())
                ? reflect(u, h.n)
                : refract(u, h.n, eta);
            r = {h.p, dir};
        }
    }
    return {0, 0, 0};
}

int main() {
    constexpr int W = 640, H = 360, SPP = 32, DEPTH = 16;
    Rng rng{42};

    std::vector<Sphere> world;
    world.push_back({{0, -1000, 0}, 1000, {DIFF, {0.5, 0.5, 0.5}, 0}});
    world.push_back({{0, 1, 0}, 1.0, {GLASS, {1, 1, 1}, 1.5}});
    world.push_back({{-2.5, 1, -0.5}, 1.0, {DIFF, {0.75, 0.22, 0.16}, 0}});
    world.push_back({{2.5, 1, -0.5}, 1.0, {METAL, {0.8, 0.72, 0.58}, 0.08}});

    for (int a = -4; a <= 4; ++a) {
        for (int b = -3; b <= 3; ++b) {
            Vec pos{a + 0.7 * rng.next(), 0.2, b + 0.7 * rng.next()};
            if ((pos - Vec{0, 0.2, 0}).len() < 1.3) continue;
            if ((pos - Vec{-2.5, 0.2, -0.5}).len() < 1.3) continue;
            if ((pos - Vec{2.5, 0.2, -0.5}).len() < 1.3) continue;
            double pick = rng.next();
            if (pick < 0.7) {
                Vec col{rng.next() * rng.next(), rng.next() * rng.next(), rng.next() * rng.next()};
                world.push_back({pos, 0.2, {DIFF, col, 0}});
            } else if (pick < 0.9) {
                Vec col{rng.range(0.5, 1), rng.range(0.5, 1), rng.range(0.5, 1)};
                world.push_back({pos, 0.2, {METAL, col, rng.range(0, 0.35)}});
            } else {
                world.push_back({pos, 0.2, {GLASS, {1, 1, 1}, 1.5}});
            }
        }
    }

    Vec eye{0, 2.2, 6.2}, target{0, 0.8, -0.2}, up{0, 1, 0};
    double fov = 32.0 * 3.14159265358979323846 / 180.0;
    double half_h = std::tan(fov * 0.5);
    double half_w = half_h * (double(W) / H);
    Vec fw = (eye - target).norm();
    Vec rt = up.cross(fw).norm();
    Vec cu = fw.cross(rt);

    FILE* fp = std::fopen("out.ppm", "w");
    if (!fp) return 1;
    std::fprintf(fp, "P3\n%d %d\n255\n", W, H);

    for (int y = H - 1; y >= 0; --y) {
        for (int x = 0; x < W; ++x) {
            Vec col{0, 0, 0};
            for (int s = 0; s < SPP; ++s) {
                double u = (x + rng.next()) / (W - 1) * 2.0 - 1.0;
                double v = (y + rng.next()) / (H - 1) * 2.0 - 1.0;
                Vec dir = rt * (u * half_w) + cu * (v * half_h) - fw;
                col = col + trace({eye, dir}, world, DEPTH, rng);
            }
            col = col / double(SPP);
            int r = int(256.0 * std::clamp(std::sqrt(col.x), 0.0, 0.999));
            int g = int(256.0 * std::clamp(std::sqrt(col.y), 0.0, 0.999));
            int b = int(256.0 * std::clamp(std::sqrt(col.z), 0.0, 0.999));
            std::fprintf(fp, "%d %d %d\n", r, g, b);
        }
    }
    std::fclose(fp);
    return 0;
}