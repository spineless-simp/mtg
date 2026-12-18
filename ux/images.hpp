#pragma once
#include <GL/glew.h>
#include <algorithm>
#include <array>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <turbojpeg.h>
#include <vector>

// Fixed public catalogs only. The loader knows neither deck order nor
// visibility. Never pass a network object ID or a hidden card identity to this
// adapter.
struct Images {
  GLuint get(int i) const { return i >= 1 && i <= limit ? textures[i] : 0; }
  bool original(int i) const { return get(i) != 0; }
  bool done() const { return processed == limit; }

  void start(int count = 40) {
    stop();
    limit = std::clamp(count, 1, 400);
    const char *dir = std::getenv("HEARTH_FACES");
    const std::string root = dir ? dir : "";
    worker = std::jthread([this, root](std::stop_token token) {
      for (int i = 1; i <= limit; ++i) {
        std::unique_lock lock(mutex);
        if (!available.wait(lock, token, [&] { return ready.size() < 3; }))
          return;
        lock.unlock();
        if (token.stop_requested())
          return;
        Job job{i, 0, 0, {}};
        if (!root.empty() &&
            decode(root + "/" + std::to_string(i) + ".jpg", job, limit > 40 ? 600 : 1200))
          mipmaps(job);
        else
          job.rgba.clear();
        lock.lock();
        ready.push_back(std::move(job));
      }
    });
  }

  // Consume missing entries immediately but upload at most one face per frame.
  void pump() {
    if (done())
      return;
    while (true) {
      std::unique_lock lock(mutex);
      if (ready.empty())
        return;
      Job job = std::move(ready.front());
      ready.pop_front();
      lock.unlock();
      available.notify_one();
      ++processed;
      if (job.rgba.empty())
        continue;
      GLint previous = 0;
      glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
      glGenTextures(1, &textures[job.id]);
      glBindTexture(GL_TEXTURE_2D, textures[job.id]);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                      GL_LINEAR_MIPMAP_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      if (GLEW_EXT_texture_filter_anisotropic) {
        GLfloat limit = 1;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &limit);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT,
                        std::min(limit, 4.f));
      }
      size_t offset = 0;
      int width = job.width, height = job.height;
      for (int level = 0;; ++level) {
        glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA8, width, height, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, job.rgba.data() + offset);
        offset += width * height * 4;
        if (width == 1 && height == 1)
          break;
        width = std::max(1, width / 2);
        height = std::max(1, height / 2);
      }
      glBindTexture(GL_TEXTURE_2D, previous);
      return;
    }
  }

  // Call before destroying the GL context, including after a partial load.
  void stop() {
    if (worker.joinable()) {
      worker.request_stop();
      worker.join();
    }
    ready.clear();
    if (processed)
      glDeleteTextures(int(textures.size()), textures.data());
    textures.fill(0);
    processed = 0;
  }

private:
  struct Job {
    int id, width, height;
    std::vector<unsigned char> rgba;
  };
  // Generate the complete chain on the worker to avoid first-use GPU mip
  // shader compilation and dependency stalls during a drag.
  static void mipmaps(Job &job) {
    size_t src = 0;
    int w = job.width, h = job.height;
    while (w > 1 || h > 1) {
      int nextW = std::max(1, w / 2), nextH = std::max(1, h / 2);
      const auto dst = job.rgba.size();
      job.rgba.resize(dst + nextW * nextH * 4);
      for (int y = 0; y < nextH; ++y) {
        auto a = job.rgba.data() + src + 2 * y * w * 4;
        auto b = h == 1 ? a : a + w * 4;
        auto out = job.rgba.data() + dst + y * nextW * 4;
        for (int x = 0; x < nextW; ++x) {
          int left = x * 8, right = w == 1 ? left : left + 4;
          for (int c = 0; c < 4; ++c)
            out[x * 4 + c] =
                (a[left + c] + a[right + c] + b[left + c] + b[right + c] + 2) /
                4;
        }
      }
      src = dst;
      w = nextW;
      h = nextH;
    }
  }

  static bool decode(const std::string &path, Job &job, int maximum = 1200) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto n = file.tellg();
    if (n <= 0 || n > 32 * 1024 * 1024)
      return false;
    std::vector<unsigned char> jpeg(static_cast<size_t>(n));
    if (!file.seekg(0).read(reinterpret_cast<char *>(jpeg.data()), n))
      return false;
    struct Decoder {
      tjhandle handle = tj3Init(TJINIT_DECOMPRESS);
      ~Decoder() {
        if (handle)
          tj3Destroy(handle);
      }
    } decoder;
    auto h = decoder.handle;
    if (!h || tj3Set(h, TJPARAM_MAXPIXELS, 48000000) ||
        tj3Set(h, TJPARAM_MAXMEMORY, 64) ||
        tj3DecompressHeader(h, jpeg.data(), jpeg.size()))
      return false;
    int w = tj3Get(h, TJPARAM_JPEGWIDTH),
        height = tj3Get(h, TJPARAM_JPEGHEIGHT);
    if (w <= 0 || height <= 0)
      return false;
    // Decode directly at the largest native JPEG scale within the GPU budget.
    int count = 0;
    auto factors = tj3GetScalingFactors(&count);
    tjscalingfactor best{0, 1};
    for (int i = 0; i < count; ++i) {
      auto f = factors[i];
      if (f.num <= f.denom && TJSCALED(std::max(w, height), f) <= maximum &&
          f.num * best.denom > best.num * f.denom)
        best = f;
    }
    if (!best.num || tj3SetScalingFactor(h, best))
      return false;
    job.width = TJSCALED(w, best);
    job.height = TJSCALED(height, best);
    job.rgba.reserve(job.width * job.height * 6);
    job.rgba.resize(job.width * job.height * 4);
    return !tj3Decompress8(h, jpeg.data(), jpeg.size(), job.rgba.data(), 0,
                           TJPF_RGBA);
  }
  std::array<GLuint, 401> textures{};
  int processed = 0, limit = 40;
  std::mutex mutex;
  std::condition_variable_any available;
  std::deque<Job> ready;
  std::jthread worker;
};
