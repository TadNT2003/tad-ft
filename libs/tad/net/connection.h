#pragma once

#include "tad/protocol/frame.h"
#include "tad/protocol/frame_decoder.h"
#include "tad/protocol/type_range.h"
#include <cstdint>
#include <queue>
#include <vector>
#include <array>
#include <memory>
#include <functional>
#include <asio/ip/tcp.hpp>
#include <asio/steady_timer.hpp>

namespace tad {
    using FrameCallback = std::function<void(const Frame&)>;
    using ClosedCallback = std::function<void()>;

    enum class ConnectionStatus {
        NotStarted, Active, Closing, Closed
    };

    class Connection : public std::enable_shared_from_this<Connection> {
        public:
            // Need to take by value and move it into the member
            explicit Connection(asio::ip::tcp::socket socket, ConnectionType type, bool is_accepting);

            void start();
            void close();
            void send(const Frame& frame);
            void on_frame(FrameCallback callback);
            void on_closed(ClosedCallback callback);

        private:
            void read_some();
            void write_front();
            void force_close();

            asio::ip::tcp::socket socket_;
            asio::steady_timer frame_timer_;
            asio::steady_timer close_timer_;
            std::array<std::uint8_t, 16 * 1024> read_data_;
            std::queue<std::vector<std::uint8_t>> send_queue_;
            std::size_t queued_bytes_ = 0;
            FrameCallback on_frame_;
            ClosedCallback on_closed_;
            FrameDecoder decoder_;
            ConnectionType type_;
            bool is_accepting_;
            ConnectionStatus status_ = ConnectionStatus::NotStarted;
    };
}
