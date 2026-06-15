#include <iostream>
#include <vector>
#include <cmath>
#include <chrono>
#include <thread>
#include <string>
#include <algorithm>
#include <cstdio>
#include <csignal>
#include <cstdlib>
#include <limits>
#include <sys/ioctl.h>
#include <unistd.h>
#include <fstream>
#include <SDL2/SDL.h>
#include <SDL2/SDL_mixer.h>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#elif defined(__FreeBSD__)
#include <sys/sysctl.h>
#include <sys/types.h>
#endif

// ANSI escape codes
const std::string RESET = "\033[0m";
const std::string MOVE_CURSOR_HOME = "\033[H";
const std::string CLEAR_SCREEN = "\033[2J";
const std::string HIDE_CURSOR = "\033[?25l";
const std::string SHOW_CURSOR = "\033[?25h";
const std::string ALT_SCREEN_ON = "\033[?1049h";
const std::string ALT_SCREEN_OFF = "\033[?1049l";
const std::string WRAP_OFF = "\033[?7l";
const std::string WRAP_ON = "\033[?7h";

// Character set for density
const std::string CHARS = " .:-=+*#%@";
constexpr float CHAR_ASPECT = 0.5f; // char pixel width / char pixel height; typical monospace ≈ 0.5
const float DIRECTOR_STAGE_SECONDS = 5.0f;
const float DIRECTOR_FADE_SECONDS = 1.2f;

constexpr float Z_EPSILON = 0.03f;

enum class Stage { PLASMA, FLARE, TUNNEL, METABALL, GOURAUD };

struct Vec3 {
    float x, y, z;
};

struct Vec2 {
    float x, y;
};

struct Pixel {
    char c = ' ';
    int r = 255, g = 255, b = 255;
    bool bold = false;
};

float clamp01(float v) {
    return std::max(0.0f, std::min(1.0f, v));
}

int sat8(int v) {
    return std::max(0, std::min(255, v));
}

float hash01(int x, int y, int seed) {
    unsigned int h = (static_cast<unsigned int>(x) * 374761393u)
                   ^ (static_cast<unsigned int>(y) * 668265263u)
                   ^ (static_cast<unsigned int>(seed) * 2246822519u);
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= (h >> 16);
    return (h & 0xFFFFFF) / 16777215.0f;
}

void addRgb(Pixel& p, int dr, int dg, int db) {
    p.r = sat8(p.r + dr);
    p.g = sat8(p.g + dg);
    p.b = sat8(p.b + db);
}

void scaleRgb(Pixel& p, float s) {
    p.r = sat8((int)(p.r * s));
    p.g = sat8((int)(p.g * s));
    p.b = sat8((int)(p.b * s));
}

// Kick pulse at ~120 BPM (every 0.5 s). Returns 0..1 kick amplitude.
float beatPulse(float t) {
    float p = t * 2.0f;
    p = p - std::floor(p); // 0..1 over each 0.5 s period
    if (p > 0.22f) return 0.0f;
    float a = 1.0f - clamp01(p / 0.22f);
    return a * a;
}

float smoothGate(float x) {
    x = clamp01(x);
    return x * x * (3.0f - 2.0f * x);
}

void plasmaColorAt(int x, int y, int width, int height, float t, int& r, int& g, int& b) {
    float fx = (float)x / std::max(1, width) - 0.5f;
    float fy = (float)y / std::max(1, height) - 0.5f;

    float val = 0.0f;
    val += std::sin(fx * 10.0f + t);
    val += std::sin(fy * 10.0f + t * 0.5f);
    val += std::sin((fx + fy) * 5.0f + t * 0.8f);
    val += std::sin(std::sqrt(fx * fx + fy * fy) * 15.0f - t);

    float norm = clamp01((val + 4.0f) / 8.0f);
    r = sat8(static_cast<int>(std::sin(t + norm * 10.0f) * 127.0f + 128.0f));
    g = sat8(static_cast<int>(std::sin(t * 0.5f + norm * 10.0f) * 127.0f + 128.0f));
    b = sat8(static_cast<int>(std::sin(t * 1.5f + norm * 10.0f) * 127.0f + 128.0f));
}

void applyGlobalFlare(std::vector<std::vector<Pixel>>& buffer, int width, int height, float t, float beat, float strength) {
    if (strength <= 0.001f) return;

    float cx = (width - 1) * 0.5f + std::sin(t * 0.65f) * width * 0.04f;
    float cy = (height - 1) * 0.5f + std::sin(t * 0.41f) * height * 0.02f;
    float pulse = 0.45f + beat * 0.55f;
    float rx = width * (0.30f + pulse * 0.22f);
    float ry = rx * CHAR_ASPECT; // keep flare visually circular

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            float dx = (x - cx) / rx;
            float dy = (y - cy) / ry;
            float d2 = dx * dx + dy * dy;
            float a = std::max(0.0f, 1.0f - d2);
            a = a * a * pulse * 0.60f * strength;
            if (a <= 0.001f) continue;

            Pixel& p = buffer[y][x];
            p.r = sat8((int)(p.r + (255 - p.r) * a));
            p.g = sat8((int)(p.g + (255 - p.g) * a));
            p.b = sat8((int)(p.b + (255 - p.b) * a));
        }
    }
}

void applyTunnelOverlay(std::vector<std::vector<Pixel>>& buffer, int width, int height, float t, float strength) {
    if (strength <= 0.001f) return;

    const float cx = (width - 1) * 0.5f;
    const float cy = (height - 1) * 0.5f;

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            float nx = ((x - cx) / (float)height) * 2.2f;
            float ny = ((y - cy) / (float)height) * (2.2f / CHAR_ASPECT); // aspect-corrected → round tunnel

            float r = std::sqrt(nx * nx + ny * ny) + 0.0008f;
            float a = std::atan2(ny, nx);
            float depth = 1.0f / r;
            float rings = std::sin(depth * 7.5f - t * 5.0f);
            float spokes = std::sin(a * 9.0f + t * 2.0f);
            float tunnel = rings * 0.65f + spokes * 0.35f;

            float pulse = clamp01(tunnel * 0.5f + 0.5f) * strength;
            if (pulse < 0.05f) continue;

            Pixel& p = buffer[y][x];
            addRgb(p, (int)(160.0f * pulse), (int)(130.0f * pulse), (int)(200.0f * pulse));
            if (pulse > 0.32f) {
                p.c = (pulse > 0.70f) ? '@' : (pulse > 0.52f ? '#' : '*');
            }
        }
    }
}

void applyMetaballsOverlay(std::vector<std::vector<Pixel>>& buffer, int width, int height, float t, float strength) {
    if (strength <= 0.001f) return;

    struct Ball { float x, y, w; };
    Ball balls[4] = {
        {std::sin(t * 1.20f) * 0.62f, std::sin(t * 1.70f + 1.2f) * 0.42f, 0.42f},
        {std::sin(t * 0.95f + 2.0f) * 0.72f, std::sin(t * 1.35f + 0.3f) * 0.38f, 0.36f},
        {std::sin(t * 1.55f + 4.0f) * 0.54f, std::sin(t * 1.10f + 2.6f) * 0.46f, 0.40f},
        {std::sin(t * 1.75f + 5.1f) * 0.48f, std::sin(t * 1.48f + 4.7f) * 0.35f, 0.33f}
    };

    for (int y = 0; y < height; ++y) {
        float ny = ((y - (height - 1) * 0.5f) / (float)height) * (2.2f / CHAR_ASPECT); // aspect-corrected
        for (int x = 0; x < width; ++x) {
            float nx = ((x - (width - 1) * 0.5f) / (float)height) * 2.2f;

            float field = 0.0f;
            for (const auto& b : balls) {
                float dx = nx - b.x;
                float dy = ny - b.y;
                field += b.w / (dx * dx + dy * dy + 0.035f);
            }

            float iso = clamp01((field * 0.19f - 0.62f) / 1.10f) * strength;
            if (iso < 0.03f) continue;

            Pixel& p = buffer[y][x];
            addRgb(p, (int)(200.0f * iso), (int)(90.0f * iso), (int)(240.0f * iso));
            if (iso > 0.22f) {
                p.c = (iso > 0.70f) ? '@' : (iso > 0.48f ? '#' : '*');
            }
        }
    }
}

struct Star { int x, y; };

struct StarfieldCache {
    std::vector<Star> stars;
    int w = 0, h = 0;

    void rebuild(int width, int height) {
        stars.clear();
        w = width;
        h = height;
        for (int y = 1; y < height - 2; ++y) {
            for (int x = 1; x < width - 1; ++x) {
                if (hash01(x, y, 73) <= 0.012f) {
                    stars.push_back({x, y});
                }
            }
        }
    }
};

void drawStarfield(std::vector<std::vector<Pixel>>& buffer, int width, int height,
                   float t, float strength, StarfieldCache& cache) {
    if (strength <= 0.001f) return;

    if (cache.stars.empty() || width != cache.w || height != cache.h) {
        cache.rebuild(width, height);
    }

    for (const auto& star : cache.stars) {
        int x = star.x, y = star.y;
        float n = hash01(x, y, 73);
        float twinkle = 0.5f + 0.5f * std::sin(t * (4.0f + n * 8.0f) + n * 50.0f);
        float vis = twinkle * strength;
        if (vis < 0.20f) continue;

        Pixel& p = buffer[y][x];
        addRgb(p, (int)(140.0f * vis), (int)(120.0f * vis), (int)(170.0f * vis));
        if (vis > 0.62f) p.c = '.';
    }
}

void dimBaseForStage(std::vector<std::vector<Pixel>>& buffer, int width, int height, Stage stage, float alpha) {
    if (stage == Stage::PLASMA || alpha <= 0.001f) return;
    float s = 1.0f - (0.25f + 0.20f * alpha); // stronger separation from base scene
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            scaleRgb(buffer[y][x], s);
        }
    }
}

void applyPostFX(std::vector<std::vector<Pixel>>& buffer, int width, int height, float t, float beat) {
    const float cx = (width - 1) * 0.5f;
    const float cy = (height - 1) * 0.5f;
    const float inv_rx = 1.0f / std::max(1.0f, width * 0.55f);
    const float inv_ry = 1.0f / std::max(1.0f, height * 0.55f);

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            Pixel& p = buffer[y][x];

            float scan = 0.92f + 0.08f * std::sin(y * 0.35f + t * 8.0f);
            float pulse = 0.95f + beat * 0.05f;

            float dx = (x - cx) * inv_rx;
            float dy = (y - cy) * inv_ry;
            // No vignette on the bottom rows used by the scroller (wave bounces ±1)
            float vignette = (y >= height - 3) ? 1.0f : (1.0f - clamp01(dx * dx + dy * dy) * 0.28f);

            float shade = scan * pulse * vignette;
            p.r = sat8((int)(p.r * shade));
            p.g = sat8((int)(p.g * shade));
            p.b = sat8((int)(p.b * shade));
        }
    }
}

void drawStageBadge(std::vector<std::vector<Pixel>>& buffer, int width, int height, Stage stage, float alpha) {
    if (alpha < 0.12f) return;
    int x0 = 2;
    int y0 = 1;
    if (y0 >= height) return;

    std::string label;
    if (stage == Stage::FLARE) label = "FLARE";
    else if (stage == Stage::TUNNEL) label = "TUNNEL";
    else if (stage == Stage::METABALL) label = "METABALL";
    else if (stage == Stage::GOURAUD) label = "GOURAUD";
    else label = "PLASMA";

    for (int i = 0; i < (int)label.size() && x0 + i < width; ++i) {
        int x = x0 + i;
        float reveal = smoothGate((alpha - 0.12f) / 0.88f);
        if (hash01(x, y0, 404 + static_cast<int>(stage)) > reveal) continue;
        Pixel& p = buffer[y0][x];
        p.c = label[i];
    }
}

// Convert hue (0..1) to normalized RGB components (0..1 each)
void hsvToRgbNorm(float hue, float& rv, float& gv, float& bv) {
    hue = std::fmod(hue, 1.0f);
    if (hue < 0.0f) hue += 1.0f;
    float h6 = hue * 6.0f;
    int hi = (int)h6 % 6;
    float f = h6 - std::floor(h6);
    float q = 1.0f - f;
    switch (hi) {
        case 0: rv = 1.0f; gv = f;    bv = 0.0f; break;
        case 1: rv = q;    gv = 1.0f; bv = 0.0f; break;
        case 2: rv = 0.0f; gv = 1.0f; bv = f;    break;
        case 3: rv = 0.0f; gv = q;    bv = 1.0f; break;
        case 4: rv = f;    gv = 0.0f; bv = 1.0f; break;
        default: rv = 1.0f; gv = 0.0f; bv = q;    break;
    }
}

void drawScroller(std::vector<std::vector<Pixel>>& buffer, int width, int height, float t, float strength) {
    if (strength <= 0.001f || width < 20 || height < 3) return;

    static const std::string msg =
        "*** ASCII KICKER 2026 *** GREETZ TO TERMINAL CODERS, DEMOSCENERS AND NIGHT OWLS *** ";

    int y0 = height - 2;
    for (int x = 0; x < width; ++x) {
        int idx = (int)(t * 20.0f + x) % (int)msg.size();
        if (idx < 0) idx += (int)msg.size();
        char ch = msg[idx];
        if (ch == ' ') continue;

        float wave = std::sin(t * 3.2f + x * 0.14f) * 0.8f;
        int y = y0 + (int)std::round(wave);
        if (y < 0 || y >= height) continue;

        float hue = std::fmod(0.18f + x * 0.012f + t * 0.09f, 1.0f);
        float rv, gv, bv;
        hsvToRgbNorm(hue, rv, gv, bv);

        int r = sat8((int)((90.0f + rv * 165.0f) * strength));
        int g = sat8((int)((90.0f + gv * 165.0f) * strength));
        int b = sat8((int)((90.0f + bv * 165.0f) * strength));

        Pixel& p = buffer[y][x];
        p.c = ch;
        p.bold = true;
        p.r = sat8((int)(p.r * (1.0f - 0.7f * strength) + r * 0.7f * strength));
        p.g = sat8((int)(p.g * (1.0f - 0.7f * strength) + g * 0.7f * strength));
        p.b = sat8((int)(p.b * (1.0f - 0.7f * strength) + b * 0.7f * strength));
    }
}

void applyStageFlash(std::vector<std::vector<Pixel>>& buffer, int width, int height, float flash) {
    if (flash <= 0.001f) return;
    flash = clamp01(flash);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            Pixel& p = buffer[y][x];
            p.r = sat8((int)(p.r + (255 - p.r) * flash));
            p.g = sat8((int)(p.g + (255 - p.g) * flash));
            p.b = sat8((int)(p.b + (255 - p.b) * flash));
        }
    }
}

void drawLogos(std::vector<std::vector<Pixel>>& buffer, int width, int height,
               const std::vector<std::string>& logo1, const std::vector<std::string>& logo2,
               float t, float alpha, float stage_time, bool is_landscape) {
    if (alpha < 0.035f || logo1.empty() || logo2.empty()) return;

    float appear = smoothGate(stage_time / DIRECTOR_FADE_SECONDS);
    float remain = smoothGate((DIRECTOR_STAGE_SECONDS - stage_time) / DIRECTOR_FADE_SECONDS);
    float reveal = smoothGate(std::min(appear, remain));
    float vanish = 1.0f - remain;

    int y_logo1, y_logo2;
    if (is_landscape) {
        // Wide screen? Logos stand guard on both flanks
        y_logo1 = (height - (int)logo1.size()) / 2;
        y_logo2 = (height - (int)logo2.size()) / 2;
    } else {
        // Tall screen? Logos stack top and bottom like old times
        y_logo1 = std::max(0, (int)std::round(1.0f - (1.0f - appear) * 3.0f - vanish * 2.0f));
        y_logo2 = (int)std::round(height - (int)logo2.size() - 1
                                  + (1.0f - appear) * 3.0f + vanish * 2.0f);
    }

    auto rainbowColor = [&](float hue, float lift, int& r, int& g, int& b) {
        float rv, gv, bv;
        hsvToRgbNorm(hue, rv, gv, bv);
        r = sat8((int)((80.0f + rv * 175.0f) * lift));
        g = sat8((int)((80.0f + gv * 175.0f) * lift));
        b = sat8((int)((80.0f + bv * 175.0f) * lift));
    };

    auto stampLogoPixel = [&](int x, int y, char ch, int r, int g, int b, float a, int seed) {
        if (x < 0 || x >= width || y < 0 || y >= height || a <= 0.001f) return;
        if (a < 0.98f && hash01(x, y, seed) > a) return;
        Pixel& p = buffer[y][x];
        p.c = ch;
        p.r = sat8((int)(p.r * (1.0f - a) + r * a));
        p.g = sat8((int)(p.g * (1.0f - a) + g * a));
        p.b = sat8((int)(p.b * (1.0f - a) + b * a));
    };

    auto drawBlock = [&](const std::vector<std::string>& lines, int x0, int y0, float hue_offset, int seed_offset) {
        int max_w = 0;
        for (const auto& l : lines) max_w = std::max(max_w, (int)l.size());
        if (max_w <= 0) return;
        float cx = (max_w - 1) * 0.5f;
        float cy = ((int)lines.size() - 1) * 0.5f;
        float transition_echo = smoothGate((1.0f - appear) * 1.25f + vanish * 1.15f);

        for (int li = 0; li < (int)lines.size() && (y0 + li) < height; ++li) {
            const std::string& line = lines[li];
            for (int ci = 0; ci < (int)line.size() && (x0 + ci) < width; ++ci) {
                char ch = line[ci];
                if (ch == ' ') continue;

                float nx = (cx > 0.0f) ? (ci - cx) / cx : 0.0f;
                float ny = (cy > 0.0f) ? (li - cy) / cy : 0.0f;
                float radius = clamp01(std::sqrt(nx * nx + ny * ny) * 0.72f);
                float noise = hash01(ci, li, seed_offset);

                float enter_edge = appear * 1.22f - radius + (noise - 0.5f) * 0.08f;
                float exit_edge = vanish * 1.18f - (1.0f - radius) + (noise - 0.5f) * 0.10f;
                float enter_mask = smoothGate(enter_edge / 0.16f);
                float exit_mask = 1.0f - smoothGate(exit_edge / 0.18f);
                float mask = reveal * enter_mask * exit_mask;
                if (mask < 0.012f) continue;

                float scatter = smoothGate((vanish - 0.12f - noise * 0.25f) / 0.55f);
                int x = x0 + ci + (int)std::round(std::sin(noise * 38.0f + t * 3.0f) * scatter * 3.0f);
                int y = y0 + li + (int)std::round(ny * scatter * 2.0f);
                if (y < 0 || y >= height) continue;

                float sweep_pos = appear * 1.45f - 0.22f + std::sin(t * 1.2f + hue_offset * 8.0f) * 0.025f;
                float sweep = clamp01(1.0f - std::abs(((float)ci / std::max(1, max_w - 1)) - sweep_pos) / 0.055f);
                sweep = smoothGate(sweep) * (1.0f - vanish);
                float shimmer = 0.92f + 0.08f * std::sin(t * 4.0f + ci * 0.23f + li * 0.47f);
                float glyph_alpha = mask * shimmer;

                float hue = hue_offset + ci * 0.035f + li * 0.08f + t * 0.12f;
                int r, g, b;
                rainbowColor(hue, 1.0f + sweep * 0.18f, r, g, b);

                stampLogoPixel(x + 1, y + 1, '.', 0, 0, 0, glyph_alpha * 0.26f, seed_offset + 17);
                if (transition_echo > 0.02f) {
                    int echo_r, echo_g, echo_b;
                    rainbowColor(hue + 0.12f, 0.82f, echo_r, echo_g, echo_b);
                    stampLogoPixel(x - 2, y, ch, echo_r, echo_g, echo_b,
                                   glyph_alpha * transition_echo * 0.34f, seed_offset + 31);
                    rainbowColor(hue - 0.12f, 0.78f, echo_r, echo_g, echo_b);
                    stampLogoPixel(x + 2, y, ch, echo_r, echo_g, echo_b,
                                   glyph_alpha * transition_echo * 0.24f, seed_offset + 47);
                }
                if (sweep > 0.08f) {
                    stampLogoPixel(x, y - 1, '.', 255, 238, 180,
                                   glyph_alpha * sweep * 0.34f, seed_offset + 59);
                }
                stampLogoPixel(x, y, ch, r, g, b, glyph_alpha, seed_offset + 71);
            }
        }
    };

    if (is_landscape) {
        // Wide again — ASCII KICKER slides in from the left, OJNEN from the right
        int max_w1 = 0, max_w2 = 0;
        for (const auto& l : logo1) max_w1 = std::max(max_w1, (int)l.size());
        for (const auto& l : logo2) max_w2 = std::max(max_w2, (int)l.size());
        float slide1 = (1.0f - appear) * -(max_w1 + 4.0f) + vanish * (max_w1 + 4.0f);
        float slide2 = (1.0f - appear) * (max_w2 + 4.0f) - vanish * (max_w2 + 4.0f);
        int x_logo1 = std::max(-max_w1, (int)std::round(2.0f + slide1));
        int x_logo2 = std::min(width, (int)std::round(width - max_w2 - 2.0f + slide2));
        drawBlock(logo1, x_logo1, y_logo1, 0.02f, 911);
        drawBlock(logo2, x_logo2, y_logo2, 0.58f, 1729);
    } else {
        // Tall again — both logos meet in the center
        int max_w1 = 0, max_w2 = 0;
        for (const auto& l : logo1) max_w1 = std::max(max_w1, (int)l.size());
        for (const auto& l : logo2) max_w2 = std::max(max_w2, (int)l.size());
        int x_logo1 = (width - max_w1) / 2;
        int x_logo2 = (width - max_w2) / 2;
        drawBlock(logo1, x_logo1, y_logo1, 0.02f, 911);
        drawBlock(logo2, x_logo2, y_logo2, 0.58f, 1729);
    }
}

struct SignalState {
    volatile std::sig_atomic_t running = 1;
    volatile std::sig_atomic_t resize = 0;
};

SignalState g_signals;

void signalHandler(int /*signum*/) {
    g_signals.running = 0;
}

void resizeHandler(int /*signum*/) {
    g_signals.resize = 1;
}

void getTerminalSize(int& w, int& h) {
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) {
        w = ws.ws_col;
        h = ws.ws_row;
    } else {
        w = 160;
        h = 45; // 16:9 visual default (160 * CHAR_ASPECT / 45 ≈ 16/9)
    }
}

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

std::string resolveAssetPath(const char* argv0, const std::string& filename) {
    char exe_path[PATH_MAX];

#if defined(__linux__)
    // Linux: /proc/self/exe symlink
    ssize_t n = readlink("/proc/self/exe", exe_path, sizeof(exe_path) - 1);
    if (n > 0) {
        exe_path[n] = '\0';
        std::string full(exe_path);
        size_t slash = full.find_last_of('/');
        if (slash != std::string::npos)
            return full.substr(0, slash + 1) + filename;
    }

#elif defined(__APPLE__)
    // macOS: _NSGetExecutablePath
    uint32_t size = sizeof(exe_path);
    if (_NSGetExecutablePath(exe_path, &size) == 0) {
        std::string full(exe_path);
        size_t slash = full.find_last_of('/');
        if (slash != std::string::npos)
            return full.substr(0, slash + 1) + filename;
    }

#elif defined(__FreeBSD__)
    // FreeBSD: sysctl KERN_PROC_PATHNAME
    size_t size = sizeof(exe_path);
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PATHNAME, -1};
    if (sysctl(mib, 4, exe_path, &size, nullptr, 0) == 0) {
        std::string full(exe_path);
        size_t slash = full.find_last_of('/');
        if (slash != std::string::npos)
            return full.substr(0, slash + 1) + filename;
    }
#endif

    // Fallback: use argv[0] directory
    if (argv0 && argv0[0] != '\0') {
        std::string arg0(argv0);
        size_t slash = arg0.find_last_of('/');
        if (slash != std::string::npos) {
            return arg0.substr(0, slash + 1) + filename;
        }
        // Also try ./argv0/../filename
        std::string cwd = "./";
        return cwd + filename;
    }

    return filename;
}

// Rotation matrix application
Vec3 rotate(Vec3 p, float ax, float ay, float az) {
    // Rotate X
    float y1 = p.y * std::cos(ax) - p.z * std::sin(ax);
    float z1 = p.y * std::sin(ax) + p.z * std::cos(ax);
    // Rotate Y
    float x2 = p.x * std::cos(ay) + z1 * std::sin(ay);
    float z2 = -p.x * std::sin(ay) + z1 * std::cos(ay);
    // Rotate Z
    float x3 = x2 * std::cos(az) - y1 * std::sin(az);
    float y3 = x2 * std::sin(az) + y1 * std::cos(az);
    return {x3, y3, z2};
}

float edgeFn(float ax, float ay, float bx, float by, float cx, float cy) {
    return (cx - ax) * (by - ay) - (cy - ay) * (bx - ax);
}

int main(int argc, char** argv) {
    int width = 0, height = 0;
    getTerminalSize(width, height);
    bool is_landscape = (width * CHAR_ASPECT >= height);
    const float scale = 0.45f; // Keep cube fully visible in viewport
    const float distance = 4.0f;

    auto start_time = std::chrono::steady_clock::now();
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);
    std::signal(SIGWINCH, resizeHandler);

    std::cout << ALT_SCREEN_ON << CLEAR_SCREEN << MOVE_CURSOR_HOME << HIDE_CURSOR << WRAP_OFF << std::flush;

    // --- Audio init ---
    Mix_Music* music = nullptr;
    bool mix_opened = false;
    bool music_loaded = false;
    std::string music_path = resolveAssetPath((argc > 0 && argv) ? argv[0] : nullptr, "ascii_kicker.mp3");
    bool sdl_init_ok = (SDL_Init(SDL_INIT_AUDIO) == 0);
    if (sdl_init_ok) {
        if (Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048) == 0) {
            mix_opened = true;
            music = Mix_LoadMUS(music_path.c_str());
            if (music) {
                Mix_PlayMusic(music, -1); // -1 = infinite loop
                music_loaded = true;
            }
        }
    }

    struct Cleanup {
        Mix_Music** music;
        bool mix_opened;
        bool music_loaded;
        bool sdl_init_ok;
        ~Cleanup() {
            std::cout << RESET << WRAP_ON << SHOW_CURSOR << ALT_SCREEN_OFF << std::flush;
            if (music_loaded) {
                Mix_HaltMusic();
                Mix_FreeMusic(*music);
            }
            if (mix_opened) {
                Mix_CloseAudio();
                Mix_Quit();
            }
            if (sdl_init_ok) SDL_Quit();
        }
    } cleanup{&music, mix_opened, music_loaded, sdl_init_ok};

    // Cube vertices
    std::vector<Vec3> vertices = {
        {-1,-1,-1}, {1,-1,-1}, {1,1,-1}, {-1,1,-1},
        {-1,-1, 1}, {1,-1, 1}, {1,1, 1}, {-1,1, 1}
    };

    // Pyramid target vertices: bottom 4 stay, top 4 collapse to apex
    const Vec3 pyramid_verts[8] = {
        {-1,-1,-1}, { 1,-1,-1}, { 0, 1.5f, 0}, { 0, 1.5f, 0},
        {-1,-1, 1}, { 1,-1, 1}, { 0, 1.5f, 0}, { 0, 1.5f, 0}
    };

    // Cube faces (triangles)
    std::vector<std::vector<int>> faces = {
        {0, 1, 2}, {0, 2, 3}, // Front
        {4, 5, 6}, {4, 6, 7}, // Back
        {0, 4, 7}, {0, 7, 3}, // Left
        {1, 5, 6}, {1, 6, 2}, // Right
        {0, 1, 5}, {0, 5, 4}, // Bottom
        {3, 2, 6}, {3, 6, 7}  // Top
    };

    // Cube edges (pairs of vertex indices)
    std::vector<std::pair<int, int>> edges = {
        {0,1}, {1,2}, {2,3}, {3,0}, {4,5}, {5,6}, {6,7}, {7,4}, {0,4}, {1,5}, {2,6}, {3,7}
    };

    std::vector<std::vector<Pixel>> buffer;
    std::vector<Vec2> projected(vertices.size());
    std::vector<float> projected_z(vertices.size());
    std::vector<float> zbuffer;
    StarfieldCache starfield_cache;
    std::string frame;

    auto resizeBuffers = [&]() {
        buffer.assign(height, std::vector<Pixel>(width));
        zbuffer.assign(static_cast<size_t>(width) * static_cast<size_t>(height),
                        std::numeric_limits<float>::max());
        frame.clear();
        frame.reserve(static_cast<size_t>(width) * static_cast<size_t>(height) * 24);
    };
    resizeBuffers();

    // Load ASCII logos (title + author) from file in same directory as binary
    std::vector<std::string> ascii_logo1, ascii_logo2;
    {
        std::string logos_path = resolveAssetPath((argc > 0 && argv) ? argv[0] : nullptr, "ascii_logos.txt");
        std::ifstream lf(logos_path);
        if (!lf.is_open())
            std::cerr << "Warning: ascii_logos.txt not found at " << logos_path << ", logos disabled\n";
        std::vector<std::string> all;
        std::string ln;
        while (std::getline(lf, ln)) {
            if (!ln.empty() && ln.back() == '\r') ln.pop_back();
            all.push_back(ln);
        }
        // Logo 1 (ASCII KICKER): lines 0-10
        for (int i = 0; i < 11 && i < (int)all.size(); ++i) ascii_logo1.push_back(all[i]);
        // Logo 2 (OJNEN 2026): lines 15-25
        for (int i = 15; i <= 25 && i < (int)all.size(); ++i) ascii_logo2.push_back(all[i]);
    }

    float shape_morph = 0.0f;      // 0 = cube, 1 = pyramid
    float morph_dir   = 1.0f;      // +1 → toward pyramid, -1 → toward cube
    bool  tunnel_was_active = false;
    int   prev_stage = -1;
    float stage_flash = 0.0f;
    auto prev_time = start_time;

    while (g_signals.running) {
        if (g_signals.resize) {
            g_signals.resize = 0;
            getTerminalSize(width, height);
            is_landscape = (width * CHAR_ASPECT >= height);
            resizeBuffers();
            std::cout << CLEAR_SCREEN << std::flush;
        }

        auto current_time = std::chrono::steady_clock::now();
        float t = std::chrono::duration<float>(current_time - start_time).count();
        float beat = beatPulse(t);
        // Director timeline: one effect per stage, clearly visible.
        float director_cycle = std::fmod(t + DIRECTOR_STAGE_SECONDS, DIRECTOR_STAGE_SECONDS * 5.0f);
        Stage stage = static_cast<Stage>((int)(director_cycle / DIRECTOR_STAGE_SECONDS));
        float stage_time = std::fmod(director_cycle, DIRECTOR_STAGE_SECONDS);
        float fade_in = smoothGate(stage_time / DIRECTOR_FADE_SECONDS);
        float fade_out = smoothGate((DIRECTOR_STAGE_SECONDS - stage_time) / DIRECTOR_FADE_SECONDS);
        float stage_alpha = std::min(fade_in, fade_out);

        float flare_strength = 0.0f;
        float tunnel_strength = 0.0f;
        float metaballs_strength = 0.0f;
        float star_strength = 0.0f;
        float gouraud_strength = 0.0f;
        if (stage == Stage::FLARE) flare_strength = stage_alpha;
        if (stage == Stage::TUNNEL) tunnel_strength = stage_alpha;
        if (stage == Stage::METABALL) metaballs_strength = stage_alpha;
        if (stage == Stage::GOURAUD) gouraud_strength = stage_alpha;
        if (stage >= Stage::TUNNEL) star_strength = stage_alpha;

        if (prev_stage != -1 && static_cast<int>(stage) != prev_stage) {
            stage_flash = 0.65f;
        }
        prev_stage = static_cast<int>(stage);
        float dt = std::chrono::duration<float>(current_time - prev_time).count();
        prev_time = current_time;
        if (stage_flash > 0.001f) {
            stage_flash = std::max(0.0f, stage_flash - 2.0f * dt);
        }

        // Persistent cube↔pyramid morph: animate during tunnel, hold shape otherwise
        bool tunnel_active = (stage == Stage::TUNNEL);
        if (tunnel_active) {
            float p = smoothGate(stage_time / DIRECTOR_FADE_SECONDS); // rises 0→1, then holds at 1
            shape_morph = (morph_dir > 0.0f) ? p : (1.0f - p);
        }
        if (!tunnel_active && tunnel_was_active) {
            // Tunnel just ended — snap to final value, flip direction for next pass
            shape_morph = (morph_dir > 0.0f) ? 1.0f : 0.0f;
            morph_dir   = -morph_dir;
        }
        tunnel_was_active = tunnel_active;

        // 1. Draw Plasma Background
        std::fill(zbuffer.begin(), zbuffer.end(), std::numeric_limits<float>::max());
        const float director_total = DIRECTOR_STAGE_SECONDS * 5.0f;
        const int pass_index = (int)std::floor(t / director_total);              // full director loop index
        const float pass_phase = std::fmod(t, director_total) / director_total;  // 0..1 within loop
        const bool plasma_fx_active = (pass_index % 2) == 1;                      // first loop off, second on

        float plasma_fx_blend = 0.0f;
        if (plasma_fx_active) {
            const float edge = 0.16f; // fade in/out over ~16% of active loop for smooth OFF<->ON transitions
            float in = smoothGate(clamp01(pass_phase / edge));
            float out = smoothGate(clamp01((1.0f - pass_phase) / edge));
            plasma_fx_blend = std::min(in, out);
        }

        // Plasma rotates and zooms on alternating loops, matching the earlier build.
        const float plasma_angle_base = 1.15f * std::sin(t * 0.62f);
        const float plasma_angle = plasma_fx_blend * plasma_angle_base;
        const float plasma_zoom = 1.0f + plasma_fx_blend * 0.35f * std::sin(t * 2.51327412287f);
        const float ca = std::cos(plasma_angle);
        const float sa = std::sin(plasma_angle);

        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                float fx = (float)x / width - 0.5f;
                float fy = (float)y / height - 0.5f;
                float tx = (fx * ca - fy * sa) * plasma_zoom;
                float ty = (fx * sa + fy * ca) * plasma_zoom;

                float val = 0;
                val += std::sin(tx * 10.0f + t);
                val += std::sin(ty * 10.0f + t * 0.5f);
                val += std::sin((tx + ty) * 5.0f + t * 0.8f);
                val += std::sin(std::sqrt(tx * tx + ty * ty) * 15.0f - t);

                float norm = (val + 4.0f) / 8.0f;
                norm = std::max(0.0f, std::min(1.0f, norm));

                int char_idx = static_cast<int>(norm * (CHARS.size() - 1));

                int r, g, b;
                int sx = static_cast<int>((tx + 0.5f) * width);
                int sy = static_cast<int>((ty + 0.5f) * height);
                plasmaColorAt(sx, sy, width, height, t, r, g, b);

                buffer[y][x] = {CHARS[char_idx], r, g, b};
            }
        }

        // 2. Draw Animated Cube
        const float center_x = (width - 1) * 0.5f;
        const float center_y = (height - 1) * 0.5f;
        const float cube_scale = is_landscape ? scale * 1.8f : scale;

        float ax = t * 0.5f + beat * 0.08f;
        float ay = t * 0.8f + std::sin(t * 0.6f) * 0.05f;
        float az = t * 0.3f + beat * 0.04f;

        for (size_t i = 0; i < vertices.size(); ++i) {
            Vec3 v = vertices[i];
            if (shape_morph > 0.001f) {
                const Vec3& pv = pyramid_verts[i];
                v.x += shape_morph * (pv.x - v.x);
                v.y += shape_morph * (pv.y - v.y);
                v.z += shape_morph * (pv.z - v.z);
            }
            Vec3 rotated = rotate(v, ax, ay, az);
            float z_proj = rotated.z + distance;
            float px = (rotated.x / z_proj) * cube_scale * (height / CHAR_ASPECT) + center_x; // aspect-corrected square
            float py = (rotated.y / z_proj) * cube_scale * height + center_y;
            projected[i] = {px, py};
            projected_z[i] = z_proj;
        }

        // Per-vertex Gouraud lighting — vertex normal = normalized vertex position (unit cube corners)
        static const float INV_SQRT3 = 0.57735027f;
        static const Vec3 vnorms[8] = {
            {-INV_SQRT3,-INV_SQRT3,-INV_SQRT3}, { INV_SQRT3,-INV_SQRT3,-INV_SQRT3},
            { INV_SQRT3, INV_SQRT3,-INV_SQRT3}, {-INV_SQRT3, INV_SQRT3,-INV_SQRT3},
            {-INV_SQRT3,-INV_SQRT3, INV_SQRT3}, { INV_SQRT3,-INV_SQRT3, INV_SQRT3},
            { INV_SQRT3, INV_SQRT3, INV_SQRT3}, {-INV_SQRT3, INV_SQRT3, INV_SQRT3},
        };
        float vlight[8] = {1,1,1,1,1,1,1,1};
        if (gouraud_strength > 0.001f) {
            float lx = std::cos(t * 0.7f), ly = std::sin(t * 0.5f) * 0.5f, lz = -0.8f;
            float ll = std::sqrt(lx * lx + ly * ly + lz * lz);
            lx /= ll; ly /= ll; lz /= ll;
            for (int vi = 0; vi < 8; ++vi) {
                Vec3 rn = rotate(vnorms[vi], ax, ay, az);
                float d = rn.x * lx + rn.y * ly + rn.z * lz;
                vlight[vi] = std::max(0.0f, d) * 0.9f + 0.35f; // 35% ambient, slight overbright on lit faces
            }
        }

        // Draw Faces (Filled) with depth test to avoid flicker/ghosting.
        for (const auto& face : faces) {
            Vec2 p1 = projected[face[0]];
            Vec2 p2 = projected[face[1]];
            Vec2 p3 = projected[face[2]];
            float z1 = projected_z[face[0]];
            float z2 = projected_z[face[1]];
            float z3 = projected_z[face[2]];
            float l1 = vlight[face[0]], l2 = vlight[face[1]], l3 = vlight[face[2]];

            // Simple bounding box for the triangle to optimize
            int min_x = std::max(0, (int)std::min({p1.x, p2.x, p3.x}));
            int max_x = std::min(width - 1, (int)std::max({p1.x, p2.x, p3.x}));
            int min_y = std::max(0, (int)std::min({p1.y, p2.y, p3.y}));
            int max_y = std::min(height - 1, (int)std::max({p1.y, p2.y, p3.y}));
            float area = edgeFn(p1.x, p1.y, p2.x, p2.y, p3.x, p3.y);
            if (area <= 0.0f) continue; // skip back-facing and degenerate triangles

            // Color for the face based on time
            int fr = static_cast<int>(std::sin(t + 2.0f) * 127 + 128);
            int fg = static_cast<int>(std::sin(t * 0.5f + 2.0f) * 127 + 128);
            int fb = static_cast<int>(std::sin(t * 1.5f + 2.0f) * 127 + 128);

            for (int iy = min_y; iy <= max_y; ++iy) {
                for (int ix = min_x; ix <= max_x; ++ix) {
                    float px = (float)ix + 0.5f;
                    float py = (float)iy + 0.5f;
                    float w1 = edgeFn(p2.x, p2.y, p3.x, p3.y, px, py) / area;
                    float w2 = edgeFn(p3.x, p3.y, p1.x, p1.y, px, py) / area;
                    float w3 = 1.0f - w1 - w2;
                    if (w1 < 0.0f || w2 < 0.0f || w3 < 0.0f) continue;

                    float z = w1 * z1 + w2 * z2 + w3 * z3;
                    size_t idx = static_cast<size_t>(iy) * static_cast<size_t>(width) + static_cast<size_t>(ix);
                    if (z < zbuffer[idx]) {
                        zbuffer[idx] = z;
                        if (gouraud_strength > 0.001f) {
                            float li = w1 * l1 + w2 * l2 + w3 * l3;
                            float lf = 1.0f - gouraud_strength + gouraud_strength * li;
                            buffer[iy][ix] = {'#', sat8((int)(fr * lf)), sat8((int)(fg * lf)), sat8((int)(fb * lf))};
                        } else {
                            buffer[iy][ix] = {'#', fr, fg, fb};
                        }
                    }
                }
            }
        }

        // Draw edges only if they are on/near visible surface.
        for (const auto& edge : edges) {
            Vec2 p1 = projected[edge.first];
            Vec2 p2 = projected[edge.second];
            float z1 = projected_z[edge.first];
            float z2 = projected_z[edge.second];

            int steps = (int)std::max(std::abs(p1.x - p2.x), std::abs(p1.y - p2.y));
            for (int i = 0; i <= steps; ++i) {
                float alpha = (steps == 0) ? 0 : (float)i / steps;
                float cur_x = p1.x + alpha * (p2.x - p1.x);
                float cur_y = p1.y + alpha * (p2.y - p1.y);

                int ix = (int)cur_x;
                int iy = (int)cur_y;

                if (ix >= 0 && ix < width && iy >= 0 && iy < height) {
                    float z = z1 + alpha * (z2 - z1);
                    size_t idx = static_cast<size_t>(iy) * static_cast<size_t>(width) + static_cast<size_t>(ix);
                    if (z <= zbuffer[idx] + Z_EPSILON) {
                        buffer[iy][ix] = {'*', 255, 255, 255};
                    }
                }
            }
        }

        // Pull back base scene during effect stages so overlays are clearly visible.
        dimBaseForStage(buffer, width, height, stage, stage_alpha);

        applyGlobalFlare(buffer, width, height, t, beat, flare_strength * 1.35f);
        applyTunnelOverlay(buffer, width, height, t, tunnel_strength * 1.35f);
        applyMetaballsOverlay(buffer, width, height, t, metaballs_strength * 1.35f);
        drawStarfield(buffer, width, height, t, star_strength, starfield_cache);
        drawScroller(buffer, width, height, t, 0.70f + 0.30f * stage_alpha);
        if (stage == Stage::PLASMA) drawLogos(buffer, width, height, ascii_logo1, ascii_logo2, t, stage_alpha, stage_time, is_landscape);
        drawStageBadge(buffer, width, height, stage, stage_alpha);
        applyStageFlash(buffer, width, height, stage_flash + beat * 0.12f);
        applyPostFX(buffer, width, height, t, beat);

        // 4. Render Buffer to Terminal
        frame.clear();
        frame += MOVE_CURSOR_HOME;
        int last_r = -1, last_g = -1, last_b = -1;
        bool last_bold = false;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const auto& p = buffer[y][x];
                if (p.bold != last_bold) {
                    frame += p.bold ? "\033[1m" : "\033[22m";
                    last_bold = p.bold;
                }
                if (p.r != last_r || p.g != last_g || p.b != last_b) {
                    char esc[32];
                    int esc_len = snprintf(esc, sizeof(esc), "\033[38;2;%d;%d;%dm", p.r, p.g, p.b);
                    if (esc_len > 0) frame.append(esc, esc_len);
                    last_r = p.r;
                    last_g = p.g;
                    last_b = p.b;
                }
                frame.push_back(p.c);
            }
            if (y < height - 1) {
                frame += "\n";
            }
        }
        std::cout << frame << std::flush;

        // Frame timing: sleep for remaining time to maintain ~33 FPS
        auto render_end = std::chrono::steady_clock::now();
        float render_ms = std::chrono::duration<float>(render_end - current_time).count() * 1000.0f;
        int sleep_ms = std::max(1, 30 - (int)(render_ms + 0.5f));
        std::this_thread::sleep_for(std::chrono::milliseconds(sleep_ms));
    }

    return 0;
}
