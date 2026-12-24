#pragma once

#include "tad/protocol/frame.h"
#include "tad/common/constants.h"
#include <cstdint>
#include <cstddef>
#include <vector>

namespace tad {
    enum class DecodeResult {
        FrameReady, NeedMoreBytes, FrameTooLarge
    };

    class FrameDecoder {
        public:
            // only meaningful after `FrameTooLarge`
            std::uint16_t rejected_request_id() const;
            void feed(const std::uint8_t* data, std::size_t size);
            // `frame` changes only on `FrameReady`
            [[nodiscard]] DecodeResult next(tad::Frame& frame);

        private:
            std::vector<std::uint8_t> buffer_;
            std::uint16_t rejected_request_id_ = 0;
            bool is_frame_too_large_ = false;
    };
}
