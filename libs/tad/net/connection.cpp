#include "tad/protocol/frame.h"
#include "tad/protocol/frame_decoder.h"
#include "tad/protocol/frame_encoder.h"
#include "tad/protocol/type_range.h"
#include "tad/net/connection.h"
#include "tad/common/constants.h"
#include "tad/common/byte_reader.h"
#include "tad/common/byte_writer.h"
#include <cstdint>
#include <queue>
#include <vector>
#include <array>
#include <memory>
#include <cassert>
#include <system_error>
#include <utility>
#include <chrono>
#include <functional>
#include <asio/ip/tcp.hpp>
#include <asio/steady_timer.hpp>
#include <asio/read.hpp>
#include <asio/write.hpp>

namespace tad {
    Connection::Connection(asio::ip::tcp::socket socket, ConnectionType type, bool is_accepting)
        : socket_(std::move(socket)),
        frame_timer_(socket_.get_executor()),
        close_timer_(socket_.get_executor()),
        type_(type),
        is_accepting_(is_accepting) {}

    void Connection::start() {
        if (status_ != ConnectionStatus::NotStarted) return;
        status_ = ConnectionStatus::Active;
        if (is_accepting_) {
            asio::async_read(socket_, asio::buffer(read_data_, sizeof(ProtocolSignatureCode)),
                [this, self = shared_from_this()](const std::error_code& e, std::size_t) {
                    if (e) {
                        force_close();
                        return;
                    }
                    ByteReader reader(read_data_.data(), sizeof(ProtocolSignatureCode));
                    std::uint32_t signature_code = reader.read_u32().value();
                    if (signature_code != ProtocolSignatureCode) {
                        force_close();
                        return;
                    }
                    read_some();
                }
            );
        }
        else {
            ByteWriter writer;
            writer.write_u32(ProtocolSignatureCode);
            send_queue_.push(writer.bytes());
            queued_bytes_ += sizeof(ProtocolSignatureCode);
            write_front();
            read_some();
        }
    }
    void Connection::close() {
        if (status_ != ConnectionStatus::Active) return;
        status_ = ConnectionStatus::Closing;
        close_timer_.expires_after(asio::chrono::seconds(2));
        close_timer_.async_wait([this, self = shared_from_this()](const std::error_code&e) {
            if (e) return;
            force_close();
        });
        if (send_queue_.empty()) {
            std::error_code ignored;
            socket_.shutdown(asio::socket_base::shutdown_send, ignored);
        }
    }
    void Connection::send(const Frame& frame) {
        assert(status_ != ConnectionStatus::NotStarted);
        if (status_ != ConnectionStatus::Active) return;
        std::vector<std::uint8_t> encoded_frame = FrameEncoder::encode(frame);
        queued_bytes_ += encoded_frame.size();
        if (queued_bytes_ > MaxFrameQueueSize) {
            force_close();
            return;
        }
        send_queue_.push(std::move(encoded_frame));
        if (send_queue_.size() == 1) write_front();
    }
    void Connection::on_frame(FrameCallback callback) {
        on_frame_ = std::move(callback);
    }
    void Connection::on_closed(ClosedCallback callback) {
        on_closed_ = std::move(callback);
    }

    void Connection::read_some() {
        socket_.async_read_some(asio::buffer(read_data_),
            [this, self = shared_from_this()](const std::error_code& e, std::size_t read_size) {
                if (e || status_ == ConnectionStatus::Closed) {
                    force_close();
                    return;
                }
                if (status_ == ConnectionStatus::Closing) {
                    read_some();
                    return;
                }
                decoder_.feed(read_data_.data(), read_size);
                Frame read_frame;
                while (true) {
                    switch (decoder_.next(read_frame)) {
                    case FrameDecodeResult::FrameReady:
                        if (is_type_allowed(type_, read_frame.type)) {
                            if (on_frame_) on_frame_(read_frame);
                            if (status_ != ConnectionStatus::Active) {
                                read_some();
                                return;
                            }
                            break;
                        }
                        force_close();
                        return;
                    case FrameDecodeResult::NeedMoreBytes:
                        read_some();
                        return;
                    case FrameDecodeResult::FrameTooLarge:
                        force_close();
                        return;
                    }
                }
            }
        );
    }
    void Connection::write_front() {
        asio::async_write(socket_, asio::buffer(send_queue_.front()),
            [this, self = shared_from_this()](const std::error_code& e, std::size_t) {
                if (e) {
                    force_close();
                    return;
                }
                queued_bytes_ -= send_queue_.front().size();
                send_queue_.pop();
                if (!send_queue_.empty()) write_front();
                else if (status_ == ConnectionStatus::Closing) {
                    std::error_code ignored;
                    socket_.shutdown(asio::socket_base::shutdown_send, ignored);
                }
            }
        );
    }
    void Connection::force_close() {
        if (status_ == ConnectionStatus::Closed) return;
        status_ = ConnectionStatus::Closed;
        frame_timer_.cancel();
        close_timer_.cancel();
        std::error_code ignored;
        socket_.close(ignored);
        if (on_closed_) on_closed_();
    }
}
