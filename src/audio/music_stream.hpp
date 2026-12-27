#ifndef RECCA_AUDIO_MUSIC_STREAM_HPP
#define RECCA_AUDIO_MUSIC_STREAM_HPP

#include "audio/apu.hpp"

#include <cstddef>
#include <vector>

namespace recca {

class Bytebeat;

// Music that can take the place of a track of the game.
class MusicStream {
public:
    virtual ~MusicStream() = default;

    // Fill samples with the next frames of 48 kHz stereo (left, right, left ...).
    // Returns false once the music is over; the rest is silence then.
    virtual bool render(float* samples, std::size_t frames) = 0;
    // Only for music from the console's sound chip.
    virtual void set_channel_options(const ChannelOptions&) {}
    // In seconds; 0 if it is not known or there is no end.
    virtual double length() const { return 0.0; }
    // For music that goes around for ever: when it has said everything twice, if the file tells.
    virtual double full_length() const { return 0.0; }
    // To another place, in seconds.  Returns where it is then, which can be a little beside it,
    // or -1 if this music cannot do that now.
    virtual bool can_seek() const { return false; }
    virtual double seek(double /*seconds*/) { return -1.0; }
    // What each channel of the chip plays now.  False if it does not say.
    virtual bool tones(std::vector<Tone>& /*to*/) const { return false; }
    // Itself, if it is a formula
    virtual Bytebeat* bytebeat() { return nullptr; }
};

} // namespace recca

#endif // RECCA_AUDIO_MUSIC_STREAM_HPP
