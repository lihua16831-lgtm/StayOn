// Standalone asset generator. Compile with C++17 + zlib, run from Source/.
// The app ships the generated files and does not link against zlib.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>
#include <iterator>
#include <cstdlib>
#include <zlib.h>
using Vec = std::vector<unsigned char>;
struct Color {
  double r, g, b;
};
Color mix(Color a, Color b, double t) {
  t = std::clamp(t, 0., 1.);
  return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}
double tile(double x, double y) {
  x = std::abs(x) - 22;
  y = std::abs(y) - 22;
  return std::hypot(std::max(0., x), std::max(0., y)) +
         std::min(std::max(x, y), 0.) - 25.5;
}
double symbol(double x, double y, bool tiny) {
  // Power arc with a glint in its upper-right opening.
  double dx = x + 1.5, dy = y - 2;
  double angle = std::atan2(dx, -dy);
  if (angle < 0)
    angle += 6.283185307;
  double a = 1.48, b = 5.57, rad = 25.5;
  double ring =
      angle >= a && angle <= b
          ? std::abs(std::hypot(dx, dy) - rad)
          : std::min(
                std::hypot(dx - rad * std::sin(a), dy + rad * std::cos(a)),
                std::hypot(dx - rad * std::sin(b), dy + rad * std::cos(b)));
  double stem = std::hypot(dx, dy - std::clamp(dy, -29., -4.));
  return std::min(stem, ring) - (tiny ? 5.9 : 5.3);
}
double glint(double x, double y, bool tiny) {
  double u = std::abs(x - 20), v = std::abs(y + 21);
  if (tiny)
    return std::max(u, v) * .52 + (u + v) * .48 - 7.7;
  double r = 11.;
  const double k = 12.1;
  return std::max(std::max(u, v) - r, k - std::hypot(u - k, v - k)) - 1.;
}
bool sample(double x, double y, bool tiny, Color &c) {
  const double d = tile(x, y);
  if (d > 0)
    return false;
  c = mix({255, 254, 249}, {255, 225, 193}, .5 + .007 * y + .003 * x);
  c = mix(
      c, {255, 255, 255},
      .62 * std::exp(-std::pow((x + 15) / 41, 2) - std::pow((y + 22) / 48, 2)));
  if (d > -1.3)
    c = mix({255, 218, 181}, {239, 161, 98}, .5 + y / 94.);
  else if (d > -2.8)
    c = mix(c, {255, 255, 255}, .75);
  double m = symbol(x, y, tiny), g = glint(x, y, tiny);
  if (!tiny) {
    double shadow = std::max(0., symbol(x, y - 2.4, tiny));
    c = mix(c, {241, 95, 7}, .14 * std::exp(-shadow * shadow / 25));
  }
  if (m < 0) {
    c = mix({255, 153, 49}, {245, 76, 8}, .5 + .014 * y + .004 * x);
    if (tiny)
      c = mix(c, {238, 68, 0}, .38);
    else if (symbol(x, y - 1.1, false) > 0)
      c = mix(c, {255, 210, 143}, .4);
  }
  if (g < 0)
    c = mix({255, 185, 63}, {255, 106, 4}, (y + 32) / 23);
  return true;
}
Vec draw(int n) {
  Vec v;
  int aa = n <= 64 ? 12 : 4;
  for (int row = 0; row < n; row++)
    for (int col = 0; col < n; col++) {
      Color sum{};
      int a = 0;
      for (int i = 0; i < aa; i++)
        for (int j = 0; j < aa; j++) {
          Color c;
          if (!sample(100. * (col + (i + .5) / aa) / n - 50,
                      100. * (row + (j + .5) / aa) / n - 50, n <= 24, c))
            continue;
          sum.r += c.r;
          sum.g += c.g;
          sum.b += c.b;
          a++;
        }
      for (double k : {sum.r, sum.g, sum.b})
        v.push_back(std::round(k / std::max(1, a)));
      v.push_back(std::round(a * 255. / (aa * aa)));
    }
  return v;
}
void put(Vec &v, uint32_t value, int n = 4) {
  for (int i = 0; i < n; i++)
    v.push_back(value >> (8 * i));
}
void big(Vec &v, uint32_t value) {
  for (int i = 3; i >= 0; i--)
    v.push_back(value >> (8 * i));
}
void chunk(Vec &v, const char *type, const Vec &data) {
  big(v, data.size());
  auto pos = v.size();
  v.insert(v.end(), type, type + 4);
  v.insert(v.end(), data.begin(), data.end());
  big(v, crc32(0, v.data() + pos, 4 + data.size()));
}
void save(const char *path, const Vec &v) {
  auto f = fopen(path, "wb");
  if (!f || fwrite(v.data(), 1, v.size(), f) != v.size() || fclose(f))
    std::abort();
}
void png(const char *path, int n, const Vec &pixels) {
  Vec v{137, 80, 78, 71, 13, 10, 26, 10}, hdr, raw;
  big(hdr, n);
  big(hdr, n);
  hdr.insert(hdr.end(), {8, 6, 0, 0, 0});
  chunk(v, "IHDR", hdr);
  for (int y = 0; y < n; y++) {
    raw.push_back(0);
    raw.insert(raw.end(), pixels.begin() + 4 * n * y,
               pixels.begin() + 4 * n * (y + 1));
  }
  uLongf size = compressBound(raw.size());
  Vec z(size);
  if (compress2(z.data(), &size, raw.data(), raw.size(), 9) != Z_OK)
    std::abort();
  z.resize(size);
  chunk(v, "IDAT", z);
  chunk(v, "IEND", {});
  save(path, v);
}
int main() {
  const int sizes[] = {16, 20, 24, 32, 40, 48, 64, 128, 256};
  Vec ico;
  put(ico, 0, 2);
  put(ico, 1, 2);
  put(ico, std::size(sizes), 2);
  int off = 6 + 16 * std::size(sizes);
  for (int n : sizes) {
    int len = 40 + 4 * n * n + n * ((n + 31) / 32) * 4;
    put(ico, n, 1);
    put(ico, n, 1);
    put(ico, 0, 2);
    put(ico, 1, 2);
    put(ico, 32, 2);
    put(ico, len);
    put(ico, off);
    off += len;
  }
  for (int n : sizes) {
    auto v = draw(n);
    put(ico, 40);
    put(ico, n);
    put(ico, 2 * n);
    put(ico, 1, 2);
    put(ico, 32, 2);
    put(ico, 0);
    put(ico, 4 * n * n);
    for (int i = 0; i < 4; i++)
      put(ico, 0);
    for (int y = n - 1; y >= 0; y--)
      for (int x = 0; x < n; x++) {
        auto pos = 4 * (y * n + x);
        for (int i : {2, 1, 0, 3})
          ico.push_back(v[pos + i]);
      }
    for (int y = n - 1; y >= 0; y--)
      for (int k = 0; k < (n + 31) / 32 * 4; k++) {
        unsigned char byte = 0;
        for (int j = 0; j < 8; j++)
          if (8 * k + j < n && !v[4 * (y * n + 8 * k + j) + 3])
            byte |= 128 >> j;
        ico.push_back(byte);
      }
    if (n == 256)
      png("assets/stayon.png", n, v);
    if (n == 16)
      png("assets/tray16.png", n, v);
    if (n == 32)
      png("assets/tray32.png", n, v);
  }
  save("assets/guard.ico", ico);
}
