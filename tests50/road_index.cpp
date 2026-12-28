// Host test of the same road index reader compiled into the 3DS app.
// Run in an empty scratch directory, with no device or game data.
#include "../port/road_index.h"
#include <cassert>
#include <vector>

int main() {
    using namespace road28;
    using Word = std::uint32_t;
    const auto first = dir[0];
    const Word original = packSize;
    const Word count = Word(std::size(dir));
    constexpr Word shift = 271;
    std::vector<Word> words = {0x30335255, original + shift, count};
    for (const auto& entry : dir) {
        words.push_back(entry.length);
        words.push_back(entry.offset + shift);
        words.push_back(entry.parts);
    }
    auto apply = [](const std::vector<Word>& input) {
        auto* out = std::fopen("test-index.bin", "wb");
        assert(out && std::fwrite(input.data(), sizeof(Word), input.size(), out) == input.size());
        assert(std::fclose(out) == 0);
        return loadIndex("test-index.bin");
    };
    assert(loadIndex("absent-index.bin") && packSize == original);
    for (auto i : {0u, 1u, 2u, 3u, 4u, 5u, 7u}) {
        auto bad = words;
        bad[i] = 0;
        assert(!apply(bad));
    }
    auto bad = words;
    bad.push_back(1);
    assert(!apply(bad));
    bad.resize(3 + (count - 1) * 3);
    assert(!apply(bad));
    bad = words;
    ++bad[bad.size() - 2];
    assert(!apply(bad));
    assert(dir[0].offset == first.offset && packSize == original);
    assert(apply(words));
    assert(packSize == original + shift);
    for (Word i = 0; i < count; ++i) {
        assert(dir[i].length == words[3 + i * 3]);
        assert(dir[i].offset == words[4 + i * 3]);
        assert(dir[i].parts == words[5 + i * 3]);
    }
    std::puts("PASS missing, truncated, trailing, malformed and relocated road directories");
}
