#pragma once

// Fixed-step time for a rules core: whole slices only, the remainder carried
// to the next call, so a run does not depend on how the frames fall
// (GHUB-0323). Header only, no widgets.
template <class Step>
void advanceFixed(double& carry, double seconds, double slice, Step&& step)
{
    if (seconds <= 0.0)
        return;
    carry += seconds;
    while (carry >= slice - 1e-9) {
        step(slice);
        carry -= slice;
    }
    if (carry < 0.0)
        carry = 0.0;
}
