#pragma once
#include "../card_audio.hpp"
#include "images.hpp"
#include <SDL3_ttf/SDL_ttf.h>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <map>
void cue(const char *);
#include "control.hpp"
Controls game;
Images faces;
void cue(const char *name) {
  using enum CardAudio::Cue;
  static const map<string, CardAudio::Cue> sounds = {
      {"pickup", Pickup}, {"place", Place},     {"draw", Draw}, {"tap", Tap},
      {"untap", Untap},   {"shuffle", Shuffle}, {"deal", Deal}};
  if (auto i = sounds.find(name); i != sounds.end())
    CardAudio::play(i->second, game.volume);
  else
    CardAudio::mute();
}
string file(string path) {
  ifstream f(path, ios::binary);
  if (!f)
    throw runtime_error(path);
  return {istreambuf_iterator<char>(f), {}};
}
GLuint shader(GLenum type, string path) {
  auto src = file(path);
  const char *str = src.c_str();
  GLuint id = glCreateShader(type);
  glShaderSource(id, 1, &str, nullptr);
  glCompileShader(id);
  int ok;
  glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[4096];
    glGetShaderInfoLog(id, sizeof log, nullptr, log);
    throw runtime_error(log);
  }
  return id;
}
GLuint texture(int w, int h, const void *data, bool repeat = false) {
  GLuint id;
  glGenTextures(1, &id);
  glBindTexture(GL_TEXTURE_2D, id);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE,
               data);
  glGenerateMipmap(GL_TEXTURE_2D);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                  GL_LINEAR_MIPMAP_LINEAR);
  for (int key : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
    glTexParameteri(GL_TEXTURE_2D, key, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
  return id;
}
void material(string path, int unit) {
  string bytes = file("assets/table/" + path + ".jpg");
  auto handle = tjInitDecompress();
  auto data = (unsigned char *)bytes.data();
  int w, h, s, c;
  if (tjDecompressHeader3(handle, data, bytes.size(), &w, &h, &s, &c) ||
      w != 2048 || h != 2048)
    throw runtime_error(path);
  vector<unsigned char> pixels(w * h * 4);
  if (tjDecompress2(handle, data, bytes.size(), pixels.data(), w, 0, h,
                    TJPF_RGBA, 0))
    throw runtime_error(path);
  tjDestroy(handle);
  glActiveTexture(GL_TEXTURE0 + unit);
  texture(w, h, pixels.data(), true);
  glActiveTexture(GL_TEXTURE0);
}
struct Text {
  GLuint id;
  float ratio;
};
map<pair<bool, string>, Text> labels;
TTF_Font *fonts[2];
Text lettering(string str, bool serif) {
  auto &t = labels[{serif, str}];
  if (!t.id) {
    auto s = TTF_RenderText_Blended(fonts[serif], str.c_str(), 0,
                                    {255, 255, 255, 255});
    if (!s)
      throw runtime_error(SDL_GetError());
    auto f = SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(s);
    t = {texture(f->w, f->h, f->pixels), float(f->w) / f->h};
    SDL_DestroySurface(f);
  }
  return t;
}
GLuint program;
int pos, shape, mode, tint, view, clockID;
float width = 1280, height = 800;
void quad(int kind, Pose p, float w, float h, float z = 0, GLuint tex = 0,
          unsigned rgb = 0xffffff, float a = 1, float pitch = 0,
          float roll = 0) {
  glUniform1i(mode, kind);
  glUniform4f(pos, p.x, p.y, z, p.a * .017453293f);
  glUniform4f(shape, w, h, pitch, roll);
  glUniform4f(tint, kind == 1 ? float(rgb) : float(rgb >> 16) / 255,
              ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f, a);
  if (tex)
    glBindTexture(GL_TEXTURE_2D, tex);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
void textAt(string str, float x, float y, float h, unsigned color = 0xffebc7,
            bool serif = true) {
  auto t = lettering(str, serif);
  quad(10, {x, y + 1.4f}, t.ratio * h, h, 0, t.id, 0, .83);
  quad(10, {x, y}, t.ratio * h, h, 0, t.id, color);
}
void setup() {
  glewExperimental = GL_TRUE;
  auto err = glewInit();
  if (err && err != GLEW_ERROR_NO_GLX_DISPLAY)
    throw runtime_error((char *)glewGetErrorString(err));
  if (!GLEW_VERSION_3_3)
    throw runtime_error("OpenGL 3.3 required");
  cout << glGetString(GL_RENDERER) << " / " << SDL_GetCurrentVideoDriver()
       << endl;
  GLuint vao;
  glGenVertexArrays(1, &vao);
  glBindVertexArray(vao);
  program = glCreateProgram();
  glAttachShader(program, shader(GL_VERTEX_SHADER, "ux/scene.vert"));
  glAttachShader(program, shader(GL_FRAGMENT_SHADER, "ux/scene.frag"));
  glLinkProgram(program);
  int ok;
  glGetProgramiv(program, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[4096];
    glGetProgramInfoLog(program, sizeof log, nullptr, log);
    throw runtime_error(log);
  }
  glUseProgram(program);
  auto u = [](const char *n) { return glGetUniformLocation(program, n); };
  pos = u("pose");
  shape = u("shape");
  mode = u("mode");
  tint = u("tint");
  view = u("viewport");
  clockID = u("tick");
  glUniform1i(u("tex"), 0);
  glUniform1i(u("grain"), 1);
  glUniform1i(u("bump"), 2);
  glUniform1i(u("timber"), 3);
  material("brown_leather_Diffuse", 1);
  material("brown_leather_nor_gl", 2);
  material("rosewood_veneer1_Diffuse", 3);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  for (int i : {0, 1}) {
    auto filename = i ? "DejaVuSerif.ttf" : "DejaVuSans.ttf";
    vector<string> candidates;
#ifdef _WIN32
    candidates.push_back(string("assets/fonts/") + filename);
    candidates.push_back(i ? "C:/Windows/Fonts/georgia.ttf"
                           : "C:/Windows/Fonts/segoeui.ttf");
    candidates.push_back("C:/Windows/Fonts/arial.ttf");
#else
    candidates.push_back(string("/usr/share/fonts/TTF/") + filename);
    candidates.push_back(string("/usr/share/fonts/truetype/dejavu/") + filename);
#endif
    for (const string &path : candidates)
      if ((fonts[i] = TTF_OpenFont(path.c_str(), 64)))
        break;
    if (!fonts[i])
      throw runtime_error(filename);
  }
}
float timeNow;
void card(int i, Pose p, float w, float z, float pitch = 0, float roll = 0,
          bool shadow = true, bool grayscale = false) {
  float h = w * 936 / 672;
  if (shadow) {
    float blur = 4 + z * .24f;
    quad(1, {p.x + z * .13f, p.y + 3 + z * .36f, p.a}, w + 2 * blur,
         h + 2 * blur, z, 0, unsigned(blur), .64, pitch, roll);
  }
  quad(4, {p.x, p.y + 1.9f, p.a}, w + 1.7, h + 1.7, z, 0,
       i ? 0x927c5a : 0x544838, 1, pitch, roll);
  quad(4, p, w + 1.7, h + 1.7, z, 0, 0x120f10, 1, pitch, roll);
  auto id = faces.get(i);
  quad(!i || (!id && !faces.done()) ? 3
       : id                         ? (grayscale ? 8 : 2)
                                    : 4,
       p, w, h, z, id, 0x343637, 1, pitch, roll);
  if (i && !id && faces.done())
    textAt(to_string(i), p.x, p.y, w * .25);
}
void environment(float candleInset = 0) {
  glUniform2f(view, width, height);
  glUniform1f(clockID, timeNow);
  glClear(GL_COLOR_BUFFER_BIT);
  quad(0, {640, 400}, width * 1.6, height * 1.55);
  for (int i = 0; i < 30; i++) {
    float phase = i * 73.15f + timeNow * .48f;
    float x = 640 + (i % 2 ? -1 : 1) *
                        (475 + 140 * sinf(i * 32.1f) + 12 * sin(phase));
    float y = 300 + 240 * cosf(i * 15.716f) + 25 * sin(phase * .65f);
    quad(12, {x, y}, 5, 5, 0, 0, 0xffdb8c, .34 + .29f * sin(phase));
  }
  // Candle bases, sidewalls and wax are separate projected layers.
  for (auto p : {Pose{9 - candleInset, 135}, Pose{1274 + candleInset, 509}}) {
    quad(12, {p.x + 7, p.y + 12}, 185, 160, 0, 0, 0, .86);
    quad(5, {p.x, p.y + 4}, 108, 108, 2);
    quad(5, p, 108, 108, 5);
    for (int k = 0; k < 10; k++)
      quad(6, {p.x, p.y - k * 1.3f}, 53, 53, 6 + 3 * k, 0,
           k == 9 ? 0xffffff : 0x997254);
    quad(12, {p.x, p.y - 21}, 180, 172, 0, 0, 0xff9d23, .33);
    quad(7, {p.x, p.y - 24}, 13, 23 + 1.5f * sin(timeNow * 5), 38, 0, 0xffffff,
         1, -.34);
    quad(12, {p.x, p.y - 21}, 77, 80, 0, 0, 0xffd069, .48);
  }
}
void capture(int w, int h, string name, string stage = "UX1") {
  auto s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
  glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, s->pixels);
  SDL_FlipSurface(s, SDL_FLIP_VERTICAL);
  if (!SDL_SavePNG(s, ("evidence/" + stage + "/" + name + ".png").c_str()))
    throw runtime_error(SDL_GetError());
  SDL_DestroySurface(s);
}

// Keep measured render resolution independent of window-manager constraints.
// Read GPU queries fifteen frames later to avoid serializing every frame.
struct BenchmarkTarget {
  GLuint buffer = 0, target = 0, queries[16]{};
  int displayW = 0, displayH = 0;
  explicit BenchmarkTarget(bool bench) {
    if (!bench)
      return;
    glGenFramebuffers(1, &buffer);
    glBindFramebuffer(GL_FRAMEBUFFER, buffer);
    glGenRenderbuffers(1, &target);
    glBindRenderbuffer(GL_RENDERBUFFER, target);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, 1920, 1080);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                              GL_RENDERBUFFER, target);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
      throw runtime_error("1080p framebuffer unavailable");

    glGenQueries(16, queries);
  }
  void begin(int &w, int &h) {
    if (!buffer)
      return;
    displayW = w;
    displayH = h;
    w = 1920;
    h = 1080;
    glBindFramebuffer(GL_FRAMEBUFFER, buffer);
  }
  void startTimer(int frame) {
    if (buffer && frame)
      glBeginQuery(GL_TIME_ELAPSED, queries[frame % 16]);
  }
  void present(int frame) {
    if (!buffer)
      return;
    if (frame)
      glEndQuery(GL_TIME_ELAPSED);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, 1920, 1080, 0, 0, displayW, displayH,
                      GL_COLOR_BUFFER_BIT, GL_LINEAR);
  }
  GLuint64 delayed(int frame) {
    GLuint64 ns;
    glGetQueryObjectui64v(queries[(frame - 15) % 16], GL_QUERY_RESULT, &ns);
    return ns;
  }
};
