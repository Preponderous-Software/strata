// The PC end of the village: reads the scene, draws pictures through the day
// and writes them as PPM files.
//
//   strata-village-day-simple [village.scene [out-directory [width height]]]
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "village.hpp"

int main(int argc, char** argv) {
    const char* scenePath = argc > 1 ? argv[1] : "tests/scenes/_village_items.scene";
    const std::string outDirectory = argc > 2 ? argv[2] : ".";
    const int width = argc > 4 ? std::atoi(argv[3]) : 640;
    const int height = argc > 4 ? std::atoi(argv[4]) : 360;

    std::vector<char> scene;
    if (FILE* file = std::fopen(scenePath, "rb")) {
        char chunk[4096];
        for (size_t n; (n = std::fread(chunk, 1, sizeof chunk, file)) > 0;) scene.insert(scene.end(), chunk, chunk + n);
        std::fclose(file);
    }
    village::Village v;
    if (!v.start(scene.data(), scene.size(), width, height)) {
        std::fprintf(stderr, "could not start with %s: %s\n", scenePath, strata_last_error());
        return 1;
    }
    const int stride = (width + 3) & ~3;
    std::vector<uint32_t> words(static_cast<size_t>(stride / 4) * static_cast<size_t>(height));
    uint8_t* picture = reinterpret_cast<uint8_t*>(words.data());
    uint8_t palette[768];
    if (!v.palette(palette)) return 1;

    const struct {
        const char* name;
        float time;
    } moments[] = {{"morning", 0.29f}, {"noon", 0.50f}, {"dusk", 0.74f}, {"night", 0.95f}};
    for (const auto& moment : moments) {
        v.setTimeOfDay(moment.time);
        uint32_t counts[4];
        if (!v.draw(picture, stride * height, stride) || !v.counts(counts)) {
            std::fprintf(stderr, "drawing failed: %s\n", strata_last_error());
            return 1;
        }
        const std::string path = outDirectory + "/village-" + moment.name + ".ppm";
        FILE* out = std::fopen(path.c_str(), "wb");
        if (!out) {
            std::fprintf(stderr, "could not write %s\n", path.c_str());
            return 1;
        }
        std::fprintf(out, "P6\n%d %d\n255\n", width, height);
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) std::fwrite(palette + 3 * picture[y * stride + x], 1, 3, out);
        }
        std::fclose(out);
        std::printf("%s: %d items, %u polygons, %u spans, %u words, %u single dots\n", path.c_str(), v.itemCount(),
                    counts[0], counts[1], counts[2], counts[3]);
    }
    return 0;
}
