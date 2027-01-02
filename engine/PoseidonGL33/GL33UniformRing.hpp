#pragma once

namespace Poseidon
{

// Write cursor of a streaming uniform buffer. Every block goes to a range
// that has not been written since the buffer was last orphaned, so the driver
// never has to wait for or copy around draws still reading older ranges.
class GL33UniformRingCursor
{
  public:
    GL33UniformRingCursor(int capacity, int alignment) : _capacity(capacity), _alignment(alignment > 0 ? alignment : 1)
    {
    }

    struct Slot
    {
        int offset;
        bool orphan;
    };

    // The slot for the next block of `size` bytes; `orphan` asks the caller to
    // discard the buffer's storage before writing, which restarts at offset 0.
    Slot Next(int size) { return Next(size, size); }

    // The same for a block bound with `boundSize` bytes of which only the first
    // `size` are written: the whole bound range fits in the buffer.
    Slot Next(int size, int boundSize)
    {
        int offset = (_used + _alignment - 1) / _alignment * _alignment;
        const bool orphan = _fresh || offset + boundSize > _capacity;
        if (orphan)
            offset = 0;
        _fresh = false;
        _used = offset + size;
        return {offset, orphan};
    }

  private:
    int _capacity;
    int _alignment;
    int _used = 0;
    bool _fresh = true;
};

} // namespace Poseidon
