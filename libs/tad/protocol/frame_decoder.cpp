#include "tad/protocol/frame.h"
#include "tad/protocol/frame_decoder.h"
#include "tad/common/constants.h"
#include "tad/common/byte_reader.h"
#include <cstdint>
#include <cstddef>
#include <vector>

namespace tad {
    std::uint16_t FrameDecoder::rejected_request_id() const {
        return this->rejected_request_id_;
    }
    void FrameDecoder::feed(const std::uint8_t* data, std::size_t size) {
        if (!this->is_frame_too_large_) {
            buffer_.insert(buffer_.end(), data, data + size);
        }
    }
    FrameDecodeResult FrameDecoder::next(tad::Frame& frame) {
        if (this->is_frame_too_large_) return FrameDecodeResult::FrameTooLarge;
        ByteReader byte_reader(this->buffer_.data(), this->buffer_.size());
        if (buffer_.size() >= FrameHeaderSize) {
            std::uint32_t frame_payload_size = byte_reader.read_u24().value();
            std::uint8_t frame_type = byte_reader.read_u8().value();
            std::uint8_t frame_flags = byte_reader.read_u8().value();
            std::uint16_t frame_request_id = byte_reader.read_u16().value();

            if (frame_payload_size > MaxPayloadSize) {
                buffer_.clear();
                this->rejected_request_id_ = frame_request_id;
                this->is_frame_too_large_ = true;
                return FrameDecodeResult::FrameTooLarge;
            }
            if (buffer_.size() < FrameHeaderSize + frame_payload_size) return FrameDecodeResult::NeedMoreBytes;

            frame.type = frame_type;
            frame.flags = frame_flags;
            frame.request_id = frame_request_id;
            frame.payload.assign(buffer_.data() + FrameHeaderSize, buffer_.data() + FrameHeaderSize + frame_payload_size);
            buffer_.erase(buffer_.begin(), buffer_.begin() + FrameHeaderSize + frame_payload_size);
            return FrameDecodeResult::FrameReady;
        }
        return FrameDecodeResult::NeedMoreBytes;
    }
}
