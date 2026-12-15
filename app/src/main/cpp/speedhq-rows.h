#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// Convert the extended row format into the four classic SpeedHQ slices.
bool unpackSpeedHqRows(const uint8_t *input, size_t size, int width, int height,
                       std::vector<uint8_t> &output);
