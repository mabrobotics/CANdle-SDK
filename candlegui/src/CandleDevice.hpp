#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>

#include "HardwareThread.hpp"
#include "commonMemory.hpp"

struct CandleDevice_S
{
    uint8_t index = 0;

    std::shared_ptr<commonMemory_S> data;
    std::unique_ptr<HardwareThread> hardware;

    std::atomic<bool> running{true};
    std::thread       thread;
};
