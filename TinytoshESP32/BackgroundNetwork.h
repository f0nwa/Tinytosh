#pragma once
#include <atomic>
#include <mutex>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

// Только для фоновых задач. Сериализуем установку TLS/MQTT с принтером
// и отдельные запросы к API. Обмен по уже открытому MQTT, HTTP-сервер
// и основной цикл никогда не ожидают этот мьютекс.
namespace BackgroundNetwork {
inline std::mutex connection;
using Lock = std::lock_guard<std::mutex>;

// По одному писателю на счётчик. До первой выборки диагностика возвращает 0.
inline std::atomic<uint32_t> syncStack{0}, bambuStack{0};
inline void sampleStack(std::atomic<uint32_t>& lowest) {
    const uint32_t value = uxTaskGetStackHighWaterMark(nullptr);
    const uint32_t previous = lowest.load();
    if (!previous || value < previous) lowest.store(value);
}
}
