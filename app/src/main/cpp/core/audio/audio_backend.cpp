#include "audio_backend.h"
#include <algorithm>
#include <cstring>

#if defined(__ANDROID__)
#include <aaudio/AAudio.h>
#include <android/log.h>
#endif

namespace dsdou::audio {
AudioBackend::~AudioBackend(){stop();}

#if defined(__ANDROID__)
bool AudioBackend::start(){
 if(stream_)return running();
 AAudioStreamBuilder* builder=nullptr;
 if(AAudio_createStreamBuilder(&builder)!=AAUDIO_OK||!builder)return false;
 AAudioStreamBuilder_setDirection(builder,AAUDIO_DIRECTION_OUTPUT);
 AAudioStreamBuilder_setFormat(builder,AAUDIO_FORMAT_PCM_I16);
 AAudioStreamBuilder_setChannelCount(builder,2);
 AAudioStreamBuilder_setSampleRate(builder,32768);
 AAudioStreamBuilder_setPerformanceMode(builder,AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
 AAudioStreamBuilder_setSharingMode(builder,AAUDIO_SHARING_MODE_SHARED);
 AAudioStreamBuilder_setDataCallback(builder,&AudioBackend::dataCallback,this);
 AAudioStreamBuilder_setErrorCallback(builder,&AudioBackend::errorCallback,this);
 const aaudio_result_t opened=AAudioStreamBuilder_openStream(builder,&stream_);
 AAudioStreamBuilder_delete(builder);
 if(opened!=AAUDIO_OK||!stream_){stream_=nullptr;return false;}
 shutdownRequested_.store(false,std::memory_order_release);
 underrunSamples_.store(0,std::memory_order_release);
 const aaudio_result_t started=AAudioStream_requestStart(stream_);
 if(started!=AAUDIO_OK){AAudioStream_close(stream_);stream_=nullptr;return false;}
 running_.store(true,std::memory_order_release);
 return true;
}
void AudioBackend::stop(){
 running_.store(false,std::memory_order_release);
 read_.store(write_.load(std::memory_order_acquire),std::memory_order_release);
 if(stream_){AAudioStream_requestStop(stream_);AAudioStream_close(stream_);stream_=nullptr;}
 shutdownRequested_.store(false,std::memory_order_release);
 underrunSamples_.store(0,std::memory_order_release);
}
void AudioBackend::service(){
 if(shutdownRequested_.exchange(false,std::memory_order_acq_rel)){stop();return;}
 const uint32_t missed=underrunSamples_.load(std::memory_order_acquire);
 if(missed>=1024u){
  const uint32_t reported=underrunSamples_.exchange(0,std::memory_order_acq_rel);
  if(reported>=1024u)__android_log_print(ANDROID_LOG_WARN,"DSDOU","AAudio ring underrun: %u silent samples",reported);
 }
}
aaudio_data_callback_result_t AudioBackend::dataCallback(AAudioStream*,void* userData,void* output,int32_t frames){
 return static_cast<AudioBackend*>(userData)->render(output,frames);
}
void AudioBackend::errorCallback(AAudioStream*,void* userData,aaudio_result_t error){
 __android_log_print(ANDROID_LOG_ERROR,"DSDOU","AAudio stream error: %d",int(error));
 static_cast<AudioBackend*>(userData)->shutdownRequested_.store(true,std::memory_order_release);
}
aaudio_data_callback_result_t AudioBackend::render(void* output,int32_t frames){
 auto* out=static_cast<int16_t*>(output);
 const uint32_t wanted=uint32_t(std::max(0,frames))*2u;
 uint32_t read=read_.load(std::memory_order_relaxed);
 const uint32_t write=write_.load(std::memory_order_acquire);
 uint32_t missing=0;
 for(uint32_t i=0;i<wanted;++i){
  if(read!=write){out[i]=ring_[read&(kCapacity-1)];++read;}
  else{out[i]=0;++missing;}
 }
 if(missing)underrunSamples_.fetch_add(missing,std::memory_order_relaxed);
 read_.store(read,std::memory_order_release);
 return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
void AudioBackend::pushSamples(const int16_t* samples,std::size_t count){
 if(!samples||count==0||!running())return;
 uint32_t write=write_.load(std::memory_order_relaxed);
 const uint32_t read=read_.load(std::memory_order_acquire);
 const uint32_t free=kCapacity-(write-read);
 const uint32_t accepted=uint32_t(std::min<std::size_t>(count,free));
 for(uint32_t i=0;i<accepted;++i)ring_[(write+i)&(kCapacity-1)]=samples[i];
 write_.store(write+accepted,std::memory_order_release);
}
#else
bool AudioBackend::start(){return false;}
void AudioBackend::stop(){running_.store(false,std::memory_order_release);}
void AudioBackend::service(){}
void AudioBackend::pushSamples(const int16_t*,std::size_t){}
#endif
}
