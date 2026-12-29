#pragma once
#include <cstdint>
#include <functional>

namespace audio {

constexpr uint32_t kRate = 48000;

// the platform output pulls interleaved stereo float frames from render
void StartOutput(std::function<void(float* out, uint32_t frames)> render);

// a title mod's own sound (one at a time): called on the output thread after the title's voices are mixed, it adds
// into out (interleaved stereo at kRate); the result is clamped afterwards. nullptr removes it.
void SetModMixer(void (*mix)(float* out, uint32_t frames));

// a title mod's own samples for an Xbox ADPCM block (36 bytes a channel) a voice is about to play: called on the output
// thread, with the title's voices locked; true: it filled out (64 frames, interleaved). A block may be asked for again.
void SetBlockDecoder(bool (*decode)(const uint8_t* block, int channels, int16_t* out));

// a title mod's volume for the music: stereo Xbox ADPCM streams (not movies), times the title's own volume; 1 leaves them as they
// are. A limiter keeps louder music from taking more than most of the output, so it doesn't clip with the other sounds.
void SetMusicGain(float gain);

}  // namespace audio
