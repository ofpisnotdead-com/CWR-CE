#pragma once

#include <utility>

namespace Poseidon
{
// step may append to list but must not otherwise touch it while the pass runs.
template <class List, class Step>
void SimulateAndCompact(List& list, Step step)
{
    int kept = 0;
    for (int i = 0; i < list.Size(); i++)
    {
        if (step(list[i]))
        {
            list[i].Free();
        }
        else
        {
            if (kept != i)
            {
                list[kept] = std::move(list[i]);
            }
            kept++;
        }
    }
    list.Resize(kept);
}
} // namespace Poseidon
