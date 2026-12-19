#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

#if defined(__ANDROID__)
#include <aaudio/AAudio.h>
#endif

namespace dsdou::audio {
class AudioBackend final {
public:
 AudioBackend()=default;
 ~AudioBackend();
 AudioBackend(const AudioBackend&)=delete;
 AudioBackend& operator=(const AudioBackend&)=delete;
 bool start();
 void stop();
 void service();
 void pushSamples(const int16_t* samples,std::size_t count);
 bool running()const{return running_.load(std::memory_order_acquire);}
private:
 static constexpr uint32_t kCapacity=1u<<15;
 alignas(64) std::array<int16_t,kCapacity> ring_{};
 alignas(64) std::atomic<uint32_t> write_{0};
 alignas(64) std::atomic<uint32_t> read_{0};
 std::atomic<bool> running_{false};
 std::atomic<bool> shutdownRequested_{false};
 std::atomic<uint32_t> underrunSamples_{0};
#if defined(__ANDROID__)
 AAudioStream* stream_=nullptr;
 static aaudio_data_callback_result_t dataCallback(AAudioStream*,void*,void*,int32_t);
 static void errorCallback(AAudioStream*,void*,aaudio_result_t);
 aaudio_data_callback_result_t render(void* output,int32_t frames);
#endif
};
}
